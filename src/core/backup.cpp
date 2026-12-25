#include "core/backup.h"

#include "core/audit.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <QScopeGuard>

#include <algorithm>

#include <windows.h>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr auto kName = "KasirStok.db"_L1;
constexpr auto kDailyPattern = "KasirStok_????-??-??.db"_L1;

QString dailyName(const QString &day)
{
    return u"KasirStok_"_s + day + u".db"_s;
}

// Ganti nama di disk yang sama, menimpa tujuan dalam satu langkah. Antivirus sering memegang file yang baru ditulis
// sebentar, jadi dicoba beberapa kali.
bool replaceFile(const QString &from, const QString &to)
{
    const auto source = QDir::toNativeSeparators(from), target = QDir::toNativeSeparators(to);
    for (int attempt = 1;; ++attempt) {
        if (MoveFileExW(reinterpret_cast<const wchar_t *>(source.utf16()), reinterpret_cast<const wchar_t *>(target.utf16()),
                        MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
            return true;
        const auto error = GetLastError();
        if (attempt == 5 || (error != ERROR_ACCESS_DENIED && error != ERROR_SHARING_VIOLATION))
            return false;
        Sleep(100);
    }
}

// Hapus file pendamping databasenya. Isinya hanya berlaku untuk database yang menulisnya: kalau tertinggal di sebelah
// database lain, SQLite menerapkannya ke sana dan merusaknya. Jadi harus hilang sebelum filenya ditukar.
bool removeCompanions(const QString &path)
{
    bool gone = true;
    for (const auto &suffix : {u"-journal"_s, u"-wal"_s, u"-shm"_s}) {
        for (int attempt = 1; QFile::exists(path + suffix) && !QFile::remove(path + suffix); ++attempt) {
            if (attempt == 5) {
                gone = false;
                break;
            }
            Sleep(100);
        }
    }
    return gone;
}

// Salin, dan tunggu sampai benar-benar tertulis di disknya. Flashdisk bisa dicabut begitu aplikasi bilang selesai.
bool copyToDisk(const QString &from, const QString &to)
{
    if (!QFile::copy(from, to))
        return false;
    QFile::setPermissions(to, QFile::ReadOwner | QFile::WriteOwner); // sumbernya bisa bertanda baca-saja
    const auto path = QDir::toNativeSeparators(to);
    HANDLE file = INVALID_HANDLE_VALUE;
    for (int attempt = 1;; ++attempt) { // file yang baru muncul sering dibuka antivirus sebentar
        file = CreateFileW(reinterpret_cast<const wchar_t *>(path.utf16()), GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                           nullptr, OPEN_EXISTING, 0, nullptr);
        if (file != INVALID_HANDLE_VALUE)
            break;
        if (attempt == 20)
            return false;
        Sleep(100);
    }
    const bool written = FlushFileBuffers(file);
    CloseHandle(file);
    return written;
}

// Terbaru dulu. Tanggal yang belum terjadi berasal dari jam komputer yang pernah salah, jadi ditaruh paling akhir.
QStringList dailyFiles(const QString &folder, const QString &today)
{
    auto files = QDir(folder).entryList({kDailyPattern}, QDir::Files, QDir::Name | QDir::Reversed);
    const auto limit = dailyName(today);
    std::stable_partition(files.begin(), files.end(), [&](const QString &name) { return name <= limit; });
    return files;
}

// Yang baru ditulis selalu urutan pertama, jadi tidak pernah ikut terhapus walau jam komputernya mundur.
template <class Allowed>
void prune(const QString &folder, const QString &today, Allowed allowed)
{
    const auto files = dailyFiles(folder, today);
    for (qsizetype i = BackupService::kKeep; i < files.size(); ++i) {
        if (const auto path = QDir(folder).filePath(files[i]); allowed(path))
            QFile::remove(path);
    }
}

// Tanda bahwa .lama hanya sisa: pemulihannya sudah selesai, tetapi filenya belum bisa dihapus.
QString leftoverMark(const QString &old)
{
    return old + u".usang"_s;
}

Error failedAt(const QString &path, const QString &detail = {})
{
    return {ErrorCode::BackupFailed, {QDir::toNativeSeparators(path)}, detail};
}

} // namespace

BackupService::BackupService(QString dataDir, const Clock &clock, const Volumes &volumes)
    : m_dataDir(std::move(dataDir)), m_clock(clock), m_volumes(volumes)
{
}

QString BackupService::databasePath() const
{
    return QDir(m_dataDir).filePath(kName);
}

QString BackupService::folder() const
{
    return QDir(m_dataDir).filePath(u"cadangan"_s);
}

BackupSettings BackupService::target(const QString &chosenFolder) const
{
    BackupSettings settings;
    settings.extraFolder = QDir::cleanPath(chosenFolder);
    const auto serial = m_volumes.serialOf(settings.extraFolder);
    if (const auto root = m_volumes.rootOf(serial); !root.isEmpty()) {
        settings.volumeSerial = serial;
        settings.relativePath = QDir(root).relativeFilePath(settings.extraFolder);
    }
    return settings;
}

// Tulis ke nama sementara, periksa seluruh isinya, baru gantikan yang lama.
Result<void> BackupService::write(const QString &source, const QString &destination) const
{
    const QFileInfo info(destination);
    if (!QFile::exists(source) || !QDir().mkpath(info.path()))
        return failedAt(info.path());
    const auto temporary = destination + u".tmp"_s;
    QFile::remove(temporary);
    auto made = Database::snapshot(source, temporary, toStored(m_clock.now()));
    if (made.ok()) {
        if (const auto checked = Database::probe(temporary); !checked.ok())
            made = checked.error();
    }
    if (!made.ok() || !replaceFile(temporary, destination)) {
        QFile::remove(temporary);
        return failedAt(info.path(), made.ok() ? u"tidak bisa mengganti nama"_s : made.error().detail);
    }
    if (QFile file(destination); file.open(QIODevice::ReadWrite)) // waktunya tampil di Pengaturan
        file.setFileTime(m_clock.now(), QFileDevice::FileModificationTime);
    return {};
}

Result<BackupOutcome> BackupService::runDaily(const BackupSettings &settings)
{
    const auto today = dayKey(m_clock.now()), name = dailyName(today);
    BackupOutcome outcome;
    outcome.path = QDir(folder()).filePath(name);
    if (const auto written = write(databasePath(), outcome.path); !written.ok())
        return written.error();
    prune(folder(), today, [](const QString &) { return true; });

    if (settings.extraFolder.isEmpty())
        return outcome;
    QString extra = settings.extraFolder;
    if (!settings.volumeSerial.isEmpty()) {
        const auto root = m_volumes.rootOf(settings.volumeSerial);
        if (root.isEmpty()) {
            outcome.extraWarning = Error{ErrorCode::BackupTargetMissing};
            return outcome;
        }
        extra = QDir(root).filePath(settings.relativePath);
    }
    const auto chosen = QDir::cleanPath(extra);
    const auto place = placeFor(chosen, outcome.path, today);
    if (!place) {
        outcome.extraWarning = failedAt(chosen, u"cadangan terakhir di sana sedang dipegang program lain"_s);
        return outcome;
    }
    extra = *place;
    if (extra != chosen)
        outcome.ownFolder = extra;
    const auto copy = QDir(extra).filePath(name);
    const auto temporary = copy + u".tmp"_s;
    QFile::remove(temporary);
    const bool good = QDir().mkpath(extra) && copyToDisk(outcome.path, temporary) && Database::probe(temporary).ok()
        && replaceFile(temporary, copy);
    if (!good) {
        QFile::remove(temporary);
        outcome.extraWarning = failedAt(extra);
        return outcome;
    }
    prune(extra, today, [&](const QString &file) { return keptHere(file, outcome.path); });
    return outcome;
}

bool BackupService::keptHere(const QString &file, const QString &mine) const
{
    if (Database::continues(file, mine))
        return true;
    const QDir here(folder());
    for (const auto &name : here.entryList({u"sebelum-pulih_*.db"_s}, QDir::Files)) {
        if (Database::continues(file, here.filePath(name)))
            return true;
    }
    // Yang rusak tidak berisi apa pun yang perlu dijaga. Yang sedang dipegang program lain belum tentu rusak.
    const auto probed = Database::probe(file);
    return !probed.ok() && probed.error().code != ErrorCode::DatabaseUnavailable && probed.error().code != ErrorCode::DatabaseTooNew;
}

std::optional<QString> BackupService::placeFor(const QString &chosen, const QString &mine, const QString &today) const
{
    const auto latest = [&](const QString &folder) {
        const auto files = dailyFiles(folder, today);
        return files.isEmpty() ? QString() : QDir(folder).filePath(files.first());
    };
    const auto free = [&](const QString &folder) { return latest(folder).isEmpty() || keptHere(latest(folder), mine); };
    const auto held = [&](const QString &folder) {
        const auto probed = Database::probe(latest(folder));
        return !probed.ok() && probed.error().code == ErrorCode::DatabaseUnavailable;
    };
    if (free(chosen))
        return chosen;
    if (held(chosen))
        return {};
    static const QRegularExpression forbidden(u"[\\\\/:*?\"<>|\\x00-\\x1f]"_s);
    const auto probed = Database::probe(mine);
    QString name = u"KasirStok "_s + (probed.ok() ? probed.value().shopName : QString());
    name = name.replace(forbidden, u" "_s).simplified();
    while (name.endsWith(u'.') || name.endsWith(u' ')) // Windows membuangnya dari akhir nama folder
        name.chop(1);
    QString folder = QDir(chosen).filePath(name);
    for (int i = 2; !free(folder); ++i) { // toko lain dengan nama yang sama
        if (held(folder))
            return {};
        folder = QDir(chosen).filePath(name + u' ' + QString::number(i));
    }
    return folder;
}

Result<QString> BackupService::backupTo(const QString &targetFolder)
{
    const auto now = m_clock.now();
    const auto path = QDir(targetFolder).filePath(u"KasirStok_"_s + dayKey(now) + now.toString(u"_HHmm"_s) + u".db"_s);
    if (const auto written = write(databasePath(), path); !written.ok())
        return written.error();
    return path;
}

Result<QString> BackupService::backupBeforeUpgrade(const QString &path, int fromVersion)
{
    const auto target = QDir(folder()).filePath(u"sebelum-pembaruan_v"_s + QString::number(fromVersion) + u'_'
                                                + dayKey(m_clock.now()) + u".db"_s);
    if (const auto written = write(path, target); !written.ok())
        return written.error();
    return target;
}

Result<BackupInfo> BackupService::inspect(const QString &file) const
{
    const auto probed = Database::probe(file);
    if (!probed.ok()) {
        auto error = probed.error();
        if (error.code == ErrorCode::DatabaseCorrupt)
            error.code = ErrorCode::BackupCorrupt;
        else if (error.code == ErrorCode::DatabaseUnavailable)
            error.code = QFileInfo(file).isFile() ? ErrorCode::BackupBusy : ErrorCode::NotKasirStok;
        return error;
    }
    if (!probed.value().hasOwner)
        return ErrorCode::BackupEmpty; // setelah dipulihkan, tidak ada yang bisa masuk
    BackupInfo info;
    info.path = file;
    info.schemaVersion = probed.value().version;
    info.itemCount = probed.value().itemCount;
    if (probed.value().lastSaleAt)
        info.lastSale = fromStored(*probed.value().lastSaleAt);
    info.history = probed.value().history;
    info.shopName = probed.value().shopName;
    info.madeAt = probed.value().madeAt ? fromStored(*probed.value().madeAt) : QFileInfo(file).lastModified();
    return info;
}

QList<BackupInfo> BackupService::daily() const
{
    QList<BackupInfo> list;
    for (const auto &name : dailyFiles(folder(), dayKey(m_clock.now()))) {
        BackupInfo info;
        info.path = QDir(folder()).filePath(name);
        info.madeAt = QFileInfo(info.path).lastModified();
        list << info;
    }
    return list;
}

std::optional<BackupInfo> BackupService::latestHealthy() const
{
    // Yang sedang dipegang antivirus ditunggu sebentar, supaya tidak malah menawarkan yang lebih lama.
    const auto healthy = [this](const QString &path) -> std::optional<BackupInfo> {
        for (int attempt = 1;; ++attempt) {
            const auto info = inspect(path);
            if (info.ok())
                return info.value();
            if (info.error().code != ErrorCode::BackupBusy || attempt == 3)
                return {};
            Sleep(300);
        }
    };
    const auto limit = dailyName(dayKey(m_clock.now()));
    std::optional<BackupInfo> best;
    QList<std::pair<qint64, QString>> later; // tanggalnya belum terjadi
    for (const auto &candidate : daily()) {
        if (QFileInfo(candidate.path).fileName() > limit)
            later << std::pair(Database::history(candidate.path).value_or(0), candidate.path);
        else if (!best)
            best = healthy(candidate.path);
    }
    // Tanggal yang belum terjadi berarti jam komputernya pernah salah, atau sedang salah sekarang, misalnya karena
    // baterainya habis. Yang seperti itu dibandingkan menurut isinya, dari yang paling lengkap.
    std::stable_sort(later.begin(), later.end(), [](const auto &a, const auto &b) { return a.first > b.first; });
    for (const auto &[history, path] : later) {
        if (best && history <= best->history)
            break;
        if (auto info = healthy(path))
            return info;
    }
    return best;
}

Result<void> BackupService::setAsideDaily()
{
    const QDir here(folder());
    for (const auto &backup : daily()) {
        const auto day = QFileInfo(backup.path).completeBaseName().section(u'_', 1);
        QString path = here.filePath(u"toko-lama_"_s + day + u".db"_s);
        for (int i = 2; QFile::exists(path); ++i)
            path = here.filePath(u"toko-lama_"_s + day + u'_' + QString::number(i) + u".db"_s);
        if (!replaceFile(backup.path, path))
            return failedAt(folder(), u"cadangan toko lama tidak bisa disisihkan"_s);
    }
    return {};
}

// Nama yang belum dipakai, supaya file pengaman tidak pernah saling menimpa.
QString BackupService::freshPath(const QString &name) const
{
    const auto now = m_clock.now();
    const auto base = QDir(folder()).filePath(name + u'_' + dayKey(now) + now.toString(u"_HHmm"_s));
    QString path = base + u".db"_s;
    for (int i = 2; QFile::exists(path); ++i)
        path = base + u'_' + QString::number(i) + u".db"_s;
    return path;
}

Result<void> BackupService::restore(const QString &file)
{
    const auto info = inspect(file);
    if (!info.ok())
        return info.error();

    const auto current = databasePath();
    const auto incoming = current + u".baru"_s;
    const auto old = current + u".lama"_s;
    const auto giveUp = [&](const QString &detail) -> Result<void> {
        QFile::remove(incoming);
        return {ErrorCode::RestoreFailed, {}, detail};
    };

    // 1. Salin dulu dan periksa salinannya. Data sekarang belum disentuh. SQLite yang menyalin, karena yang dipilih bisa
    // KasirStok.db dari komputer lama yang tidak sempat ditutup: penjualan terakhirnya masih di -wal di sebelahnya.
    QFile::remove(incoming);
    removeCompanions(incoming);
    if (!QDir().mkpath(folder()))
        return giveUp(u"tidak bisa membuat folder cadangan"_s);
    if (const auto copied = Database::snapshot(file, incoming, toStored(info.value().madeAt), true); !copied.ok())
        return giveUp(copied.error().detail);
    if (const auto checked = Database::probe(incoming); !checked.ok())
        return giveUp(checked.error().detail);

    // 2. Amankan data sekarang. Kalau sudah rusak, file aslinya yang disimpan.
    bool damaged = false;
    if (QFile::exists(current)) {
        const auto safety = write(current, freshPath(u"sebelum-pulih"_s));
        damaged = !safety.ok();
        if (damaged) {
            const auto state = Database::probe(current);
            if (state.ok() || state.error().code == ErrorCode::DatabaseUnavailable)
                return giveUp(safety.error().detail); // tidak rusak, hanya belum bisa dicadangkan: disk penuh, atau sedang dipegang
        }
    }

    // 3. Tukar file.
    for (const auto &leftover : {old, leftoverMark(old)}) { // tandanya tidak boleh berlaku untuk .lama yang baru
        if (QFile::exists(leftover) && !QFile::remove(leftover))
            return giveUp(u"sisa pemulihan sebelumnya masih dipegang program lain"_s);
    }
    if (QFile::exists(current) && !replaceFile(current, old))
        return giveUp(u"database masih dipakai program lain"_s);
    if (!removeCompanions(current)) {
        replaceFile(old, current); // masih miliknya sendiri
        return giveUp(u"-wal masih dipakai program lain"_s);
    }
    bool good = replaceFile(incoming, current);

    // 4. Buka sungguhan; cadangan dari versi lama ikut diperbarui di sini. Selama tanda cadangannya belum terhapus,
    // recoverInterrupted() menganggap pemulihannya belum selesai.
    if (good) {
        auto opened = Database::open(current);
        good = opened.ok();
        if (good) {
            auto db = opened.take();
            Transaction finish(*db);
            good = Query(*db, u"DELETE FROM settings WHERE key = 'backup.made'"_s).ok()
                && audit(*db, m_clock, {}, u"restore"_s,
                         {{u"file"_s, QFileInfo(file).fileName()}, {u"made"_s, dayKey(info.value().madeAt)}})
                && finish.commit();
        }
    }
    if (!good) {
        QFile::remove(current);
        // Kalau ini pun gagal, recoverInterrupted() mengembalikannya waktu aplikasi dibuka lagi.
        const bool back = removeCompanions(current) && replaceFile(old, current);
        return giveUp(back ? u"database hasil pemulihan tidak bisa dibuka"_s : u"data semula masih di .lama"_s);
    }
    // File rusaknya disimpan. Kalau sekarang belum bisa dipindahkan, recoverInterrupted() mencobanya lagi nanti.
    if ((!damaged || replaceFile(old, freshPath(u"rusak"_s))) && QFile::exists(old) && !QFile::remove(old)) {
        QFile mark(leftoverMark(old));
        (void)mark.open(QIODevice::WriteOnly);
    }
    return {};
}

bool BackupService::recoverInterrupted() const
{
    const auto current = databasePath(), old = current + u".lama"_s, incoming = current + u".baru"_s;
    QFile::remove(incoming);
    removeCompanions(incoming);
    if (!QFile::exists(current) && !removeCompanions(current)) // databasenya hilang, tetapi -wal di sebelahnya tertinggal
        return false;
    const auto tidy = qScopeGuard([&] { removeCompanions(old); }); // juga jejak dari memeriksa file lama
    if (QFile::exists(leftoverMark(old))) {
        if (!QFile::exists(old) || QFile::remove(old))
            QFile::remove(leftoverMark(old));
        return true;
    }
    if (!QFile::exists(old))
        return true;

    if (!QFile::exists(current)) // terputus sebelum file baru terpasang
        return replaceFile(old, current);

    if (QFile::exists(current + u"-journal"_s)) // terputus waktu file baru dibuka untuk pertama kali
        Database::settle(current);
    const auto locked = [](const Result<DatabaseInfo> &probed) {
        return !probed.ok() && probed.error().code == ErrorCode::DatabaseUnavailable;
    };
    const auto now = Database::probe(current), before = Database::probe(old);
    if (locked(now))
        return false; // sedang dipegang program lain, belum tentu rusak
    if (!now.ok() && now.error().code == ErrorCode::DatabaseTooNew)
        return true; // ditolak waktu dibuka, tanpa mengubah apa pun
    const bool usable = now.ok() && now.value().hasOwner;
    if (!usable || now.value().madeAt) { // pemulihannya belum selesai, atau yang terpasang tidak bisa dipakai
        if (locked(before))
            return false;
        // Data semula kembali. Yang baru hanya dipertahankan kalau data semula rusak atau masih toko kosong.
        if (usable ? before.ok() && before.value().hasOwner : now.ok() || before.ok()) {
            if (!now.ok() && (!QDir().mkpath(folder()) || !replaceFile(current, freshPath(u"rusak"_s))))
                return false;
            return removeCompanions(current) && replaceFile(old, current);
        }
    }

    // File baru yang dipakai. Data semula sudah ada di sebelum-pulih_*.db, kecuali kalau memang rusak.
    if (before.ok())
        QFile::remove(old);
    else if (!locked(before) && QDir().mkpath(folder()))
        replaceFile(old, freshPath(u"rusak"_s));
    return true;
}

} // namespace ks
