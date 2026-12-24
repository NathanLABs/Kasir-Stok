#include "core/backup.h"

#include "core/audit.h"

#include <QDir>
#include <QFile>
#include <QFileInfo>

#include <windows.h>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr auto kName = "KasirStok.db"_L1;
constexpr auto kDailyPattern = "KasirStok_????-??-??.db"_L1;

// Ganti nama di disk yang sama, menimpa tujuan dalam satu langkah.
bool replaceFile(const QString &from, const QString &to)
{
    return MoveFileExW(reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(from).utf16()),
                       reinterpret_cast<const wchar_t *>(QDir::toNativeSeparators(to).utf16()),
                       MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH);
}

QStringList dailyFiles(const QString &folder)
{
    return QDir(folder).entryList({kDailyPattern}, QDir::Files, QDir::Name | QDir::Reversed);
}

void prune(const QString &folder)
{
    const auto files = dailyFiles(folder);
    for (qsizetype i = BackupService::kKeep; i < files.size(); ++i)
        QFile::remove(QDir(folder).filePath(files[i]));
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
    const auto name = u"KasirStok_"_s + dayKey(m_clock.now()) + u".db"_s;
    BackupOutcome outcome;
    outcome.path = QDir(folder()).filePath(name);
    if (const auto written = write(databasePath(), outcome.path); !written.ok())
        return written.error();
    prune(folder());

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
    const auto copy = QDir(extra).filePath(name);
    const auto temporary = copy + u".tmp"_s;
    QFile::remove(temporary);
    const bool good = QDir().mkpath(extra) && QFile::copy(outcome.path, temporary) && Database::probe(temporary).ok()
        && replaceFile(temporary, copy);
    if (!good) {
        QFile::remove(temporary);
        outcome.extraWarning = failedAt(extra);
        return outcome;
    }
    prune(extra);
    return outcome;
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
            error.code = ErrorCode::NotKasirStok;
        return error;
    }
    BackupInfo info;
    info.path = file;
    info.schemaVersion = probed.value().version;
    info.itemCount = probed.value().itemCount;
    if (probed.value().lastSaleAt)
        info.lastSale = fromStored(*probed.value().lastSaleAt);
    info.madeAt = probed.value().madeAt ? fromStored(*probed.value().madeAt) : QFileInfo(file).lastModified();
    return info;
}

QList<BackupInfo> BackupService::daily() const
{
    QList<BackupInfo> list;
    for (const auto &name : dailyFiles(folder())) {
        BackupInfo info;
        info.path = QDir(folder()).filePath(name);
        info.madeAt = QFileInfo(info.path).lastModified();
        list << info;
    }
    return list;
}

std::optional<BackupInfo> BackupService::latestHealthy() const
{
    for (const auto &candidate : daily()) {
        if (const auto info = inspect(candidate.path); info.ok())
            return info.value();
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

    // 1. Salin dulu dan periksa salinannya. Data sekarang belum disentuh.
    QFile::remove(incoming);
    if (!QDir().mkpath(folder()) || !QFile::copy(file, incoming))
        return giveUp(u"tidak bisa menyalin cadangan"_s);
    QFile::setPermissions(incoming, QFile::ReadOwner | QFile::WriteOwner); // flashdisk bisa memberi tanda baca-saja
    if (const auto checked = Database::probe(incoming); !checked.ok())
        return giveUp(checked.error().detail);

    // 2. Amankan data sekarang. Kalau sudah rusak, file aslinya yang disimpan.
    bool damaged = false;
    if (QFile::exists(current)) {
        const auto safety = write(current, freshPath(u"sebelum-pulih"_s));
        damaged = !safety.ok();
        if (damaged && Database::probe(current).ok())
            return giveUp(safety.error().detail); // sehat tapi tidak bisa dicadangkan, misalnya disk penuh
    }

    // 3. Tukar file. -wal lama harus hilang, karena isinya milik database yang lama.
    QFile::remove(old);
    if (QFile::exists(current) && !replaceFile(current, old))
        return giveUp(u"database masih dipakai program lain"_s);
    for (const auto &suffix : {u"-wal"_s, u"-shm"_s})
        QFile::remove(current + suffix);
    bool good = replaceFile(incoming, current);

    // 4. Buka sungguhan; cadangan dari versi lama ikut diperbarui di sini.
    if (good) {
        auto opened = Database::open(current);
        good = opened.ok();
        if (good) {
            auto db = opened.take();
            Query(*db, u"DELETE FROM settings WHERE key = 'backup.made'"_s);
            good = audit(*db, m_clock, {}, u"restore"_s,
                         {{u"file"_s, QFileInfo(file).fileName()}, {u"made"_s, dayKey(info.value().madeAt)}});
        }
    }
    if (!good) {
        for (const auto &suffix : {u""_s, u"-wal"_s, u"-shm"_s})
            QFile::remove(current + suffix);
        replaceFile(old, current);
        return giveUp(u"database hasil pemulihan tidak bisa dibuka"_s);
    }
    if (damaged)
        replaceFile(old, freshPath(u"rusak"_s));
    QFile::remove(old);
    return {};
}

void BackupService::recoverInterrupted(const QString &dataDir)
{
    const auto current = QDir(dataDir).filePath(kName);
    const auto old = current + u".lama"_s;
    // Terputus sebelum file baru terpasang: kembalikan yang lama. Sesudahnya: file baru sudah diperiksa,
    // dan data lama ada di sebelum-pulih_*.db.
    if (!QFile::exists(current) && QFile::exists(old))
        replaceFile(old, current);
    QFile::remove(old);
    QFile::remove(current + u".baru"_s);
}

} // namespace ks
