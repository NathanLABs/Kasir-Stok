#include "core/backup.h"
#include "support.h"

#include <QDir>
#include <QFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTest>

#include <atomic>
#include <thread>

#include <windows.h>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

class FakeVolumes : public Volumes
{
public:
    QString root;
    QString serialOf(const QString &path) const override { return path.startsWith(root) ? u"1A2B-3C4D"_s : QString(); }
    QString rootOf(const QString &serial) const override { return serial == "1A2B-3C4D"_L1 ? root : QString(); }
};

struct BackupShop : Shop
{
    BackupShop() : backup(dir.path(), clock, volumes) {}

    QString folder() const { return dir.filePath(u"cadangan"_s); }
    QStringList files(const QString &where, const QString &pattern = u"*"_s) const
    {
        return QDir(where).entryList({pattern}, QDir::Files, QDir::Name);
    }

    QString dump() const { return contents(*db); }

    static QString contents(const Database &from)
    {
        QString text;
        for (const auto &sql :
             {u"SELECT id, name, stock_qty, stock_value, archived FROM items ORDER BY id"_s,
              u"SELECT id, name, price, barcode, active FROM item_units ORDER BY id"_s,
              u"SELECT id, token, day, number, total, created_at FROM sales ORDER BY id"_s,
              u"SELECT id, sale_id, item_name, qty, cost FROM sale_lines ORDER BY id"_s,
              u"SELECT id, item_id, kind, qty, value FROM stock_moves ORDER BY id"_s,
              u"SELECT id, name, hex(pin_hash), role, active FROM users ORDER BY id"_s,
              u"SELECT key, value, '', '', '' FROM settings ORDER BY key"_s,
              u"SELECT key, hex(data), '', '', '' FROM assets ORDER BY key"_s}) {
            Query q(from, sql);
            while (q.next()) {
                for (int c = 0; c < 5; ++c)
                    text += q.text(c) + u'|';
                text += u'\n';
            }
            text += u"--\n"_s;
        }
        return text;
    }

    FakeVolumes volumes;
    BackupService backup;
};

class Hold
{
public:
    explicit Hold(const QString &path)
        : m_file(CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ, FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, 0, nullptr))
    {
        if (m_file == INVALID_HANDLE_VALUE)
            qFatal("Tidak bisa memegang %s", qPrintable(path));
    }
    ~Hold() { CloseHandle(m_file); }
    Hold(const Hold &) = delete;
    Hold &operator=(const Hold &) = delete;

private:
    HANDLE m_file;
};

void cutPower(const QString &path)
{
    const auto crashed = path + u".mati"_s;
    {
        auto raw = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"mati"_s);
        raw.setDatabaseName(path);
        QVERIFY(raw.open());
        QSqlQuery q(raw);
        for (const auto &sql : {u"PRAGMA journal_mode = DELETE"_s, u"PRAGMA cache_size = 5"_s, u"BEGIN IMMEDIATE"_s, u"CREATE TABLE sisa (isi)"_s,
                                u"INSERT INTO sisa WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 2000)"
                                 " SELECT randomblob(900) FROM n"_s})
            QVERIFY2(q.exec(sql), qPrintable(q.lastError().text()));
        for (const auto &suffix : {u""_s, u"-journal"_s})
            QVERIFY(QFile::copy(path + suffix, crashed + suffix));
        q.exec(u"ROLLBACK"_s);
    }
    QSqlDatabase::removeDatabase(u"mati"_s);
    for (const auto &suffix : {u""_s, u"-journal"_s}) {
        QFile::remove(path + suffix);
        QVERIFY(QFile::rename(crashed + suffix, path + suffix));
    }
}

void spoil(const QString &path)
{
    QFile f(path);
    QVERIFY(f.open(QIODevice::ReadWrite));
    f.seek(f.size() / 3);
    f.write(QByteArray(int(f.size() / 3), '\x55'));
}

} // namespace

class TstBackup : public QObject
{
    Q_OBJECT
private slots:
    void waktunyaMenurutJamAplikasi()
    {
        BackupShop shop;
        QVERIFY(shop.backup.runDaily({}).ok());
        QCOMPARE(shop.backup.daily().first().madeAt.toString(Qt::ISODate), shop.clock.t.toString(Qt::ISODate));
    }

    void harian_utuhDanBisaDibuka()
    {
        BackupShop shop;
        shop.seedMockItems();
        QVERIFY(shop.settings->setAsset(AssetKey::Logo, "gambar logo").ok());
        shop.sell(shop.mockCart());
        const auto made = shop.backup.runDaily({});
        QVERIFY(made.ok());
        QCOMPARE(made.value().path, shop.dir.filePath(u"cadangan/KasirStok_2026-12-23.db"_s));
        QVERIFY(!made.value().extraWarning);

        const auto info = shop.backup.inspect(made.value().path);
        QVERIFY(info.ok());
        QCOMPARE(info.value().schemaVersion, 2);
        QCOMPARE(info.value().itemCount, 24);
        QCOMPARE(info.value().madeAt, shop.clock.now());
        QCOMPARE(info.value().lastSale, std::optional(shop.clock.now()));

        auto copy = Database::open(made.value().path);
        QVERIFY(copy.ok());
        Query q(*copy.value(), u"SELECT data FROM assets WHERE key = 'logo'"_s);
        QVERIFY(q.next());
        QCOMPARE(q.blob(0), QByteArray("gambar logo"));
    }

    void harian_satuFilePerHari()
    {
        BackupShop shop;
        shop.seedMockItems();
        QVERIFY(shop.backup.runDaily({}).ok());
        shop.sell(shop.cart({{"mi", 1000}}));
        QVERIFY(shop.backup.runDaily({}).ok());
        QCOMPARE(shop.files(shop.folder()), QStringList{u"KasirStok_2026-12-23.db"_s});
        QVERIFY(shop.backup.inspect(shop.folder() + u"/KasirStok_2026-12-23.db"_s).value().lastSale);
    }

    void harian_simpanTigaPuluh()
    {
        BackupShop shop;
        const auto manual = shop.backup.backupTo(shop.folder());
        QVERIFY(manual.ok());
        QCOMPARE(QFileInfo(manual.value()).fileName(), u"KasirStok_2026-12-23_0700.db"_s);
        QFile note(shop.folder() + u"/catatan.txt"_s);
        QVERIFY(note.open(QIODevice::WriteOnly));
        note.close();
        for (int i = 0; i < 35; ++i) {
            QVERIFY(shop.backup.runDaily({}).ok());
            shop.clock.t = shop.clock.t.addDays(1);
        }
        const auto kept = shop.files(shop.folder(), u"KasirStok_????-??-??.db"_s);
        QCOMPARE(kept.size(), 30);
        QCOMPARE(kept.first(), u"KasirStok_2026-12-28.db"_s);
        QCOMPARE(kept.last(), u"KasirStok_2027-01-26.db"_s);
        QVERIFY(QFile::exists(manual.value()));
        QVERIFY(note.exists());
        QCOMPARE(shop.backup.daily().size(), 30);
        QCOMPARE(shop.backup.daily().first().path, shop.folder() + u"/KasirStok_2027-01-26.db"_s);
    }

    void jamMundur_cadanganBaruTetapAda()
    {
        BackupShop shop;
        QTemporaryDir other;
        const BackupSettings target{other.path(), {}, {}};
        for (int i = 0; i < 30; ++i) {
            QVERIFY(shop.backup.runDaily(target).ok());
            shop.clock.t = shop.clock.t.addDays(1);
        }
        shop.clock.t = QDateTime({2015, 1, 1}, {8, 0});
        const auto made = shop.backup.runDaily(target);
        QVERIFY(made.ok());
        QVERIFY(!made.value().extraWarning);
        QVERIFY(QFile::exists(made.value().path));
        QVERIFY(QFile::exists(other.filePath(u"KasirStok_2015-01-01.db"_s)));
        QCOMPARE(shop.files(shop.folder()).size(), 30);
        QCOMPARE(shop.files(other.path()).size(), 30);
    }

    void jamPernahTerlaluMaju_bukanCadanganTerbaru()
    {
        BackupShop shop;
        shop.clock.t = QDateTime({2099, 1, 1}, {8, 0});
        QVERIFY(shop.backup.runDaily({}).ok());
        shop.clock.t = QDateTime({2026, 12, 23}, {8, 0});
        const auto today = shop.backup.runDaily({}).value().path;
        QCOMPARE(shop.backup.daily().first().path, today);
        QCOMPARE(shop.backup.latestHealthy()->path, today);
        for (int i = 0; i < 30; ++i) {
            shop.clock.t = shop.clock.t.addDays(1);
            QVERIFY(shop.backup.runDaily({}).ok());
        }
        QVERIFY(!QFile::exists(shop.folder() + u"/KasirStok_2099-01-01.db"_s));
    }

    void gagalMenulis_yangLamaTidakDihapus()
    {
        BackupShop shop;
        for (int i = 0; i < 30; ++i) {
            QVERIFY(shop.backup.runDaily({}).ok());
            shop.clock.t = shop.clock.t.addDays(1);
        }
        QVERIFY(QDir().mkpath(shop.folder() + u"/KasirStok_2027-01-22.db.tmp/isi"_s));
        const auto r = shop.backup.runDaily({});
        QVERIFY(!r.ok());
        QCOMPARE(r.error().code, ErrorCode::BackupFailed);
        QCOMPARE(shop.files(shop.folder(), u"KasirStok_*.db"_s).size(), 30);
    }

    void folderCadanganTidakBisaDibuat()
    {
        BackupShop shop;
        QFile blocker(shop.folder());
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        QCOMPARE(shop.backup.runDaily({}).error().code, ErrorCode::BackupFailed);
    }

    void folderTambahan_ikutTersalin()
    {
        BackupShop shop;
        QTemporaryDir other;
        const BackupSettings target{other.filePath(u"toko/cadangan"_s), {}, {}};
        for (int i = 0; i < 32; ++i) {
            const auto made = shop.backup.runDaily(target);
            QVERIFY(made.ok() && !made.value().extraWarning);
            shop.clock.t = shop.clock.t.addDays(1);
        }
        QCOMPARE(shop.files(target.extraFolder).size(), 30);
        QVERIFY(shop.backup.inspect(target.extraFolder + u"/KasirStok_2027-01-23.db"_s).ok());
    }

    void folderTambahan_gagalTidakMenggagalkanYangLokal()
    {
        BackupShop shop;
        QFile blocker(shop.dir.filePath(u"penghalang"_s));
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        const auto made = shop.backup.runDaily({shop.dir.filePath(u"penghalang/cadangan"_s), {}, {}});
        QVERIFY(made.ok());
        QCOMPARE(made.value().extraWarning->code, ErrorCode::BackupFailed);
        QVERIFY(QFile::exists(made.value().path));
    }

    void folderTambahan_komputerLain_tidakMenimpaYangLebihBaru()
    {
        BackupShop shop;
        shop.seedMockItems();
        QVERIFY(shop.settings->setShop({u"Toko: Berkah / Jaya."_s, {}, {}, {}}).ok());
        QTemporaryDir flash, laptopDir;
        const BackupSettings target{flash.path(), {}, {}};
        shop.sell(shop.cart({{"mi", 1000}}));
        QVERIFY(shop.backup.runDaily(target).ok());
        shop.clock.t = shop.clock.t.addDays(1);
        shop.sell(shop.cart({{"mi", 1000}}));
        const auto here = shop.backup.runDaily(target);
        QVERIFY(here.ok() && !here.value().extraWarning);
        QVERIFY(here.value().ownFolder.isEmpty());
        const auto newest = flash.filePath(u"KasirStok_2026-12-24.db"_s);
        const auto before = shop.backup.inspect(newest).value().history;

        BackupService laptop(laptopDir.path(), shop.clock, shop.volumes);
        QVERIFY(laptop.restore(flash.filePath(u"KasirStok_2026-12-23.db"_s)).ok());
        const auto made = laptop.runDaily(target);
        QVERIFY(made.ok() && !made.value().extraWarning);
        QCOMPARE(shop.backup.inspect(newest).value().history, before);
        const auto own = flash.filePath(u"KasirStok Toko Berkah Jaya"_s);
        QCOMPARE(made.value().ownFolder, own);
        QCOMPARE(shop.backup.inspect(own + u"/KasirStok_2026-12-24.db"_s).value().lastSale->date(), QDate(2026, 12, 23));

        shop.clock.t = shop.clock.t.addDays(1);
        shop.sell(shop.cart({{"mi", 1000}}));
        QVERIFY(shop.backup.runDaily(target).value().ownFolder.isEmpty());
        QVERIFY(laptop.restore(newest).ok());
        QCOMPARE(laptop.runDaily(target).value().ownFolder, own);
    }

    void folderTambahan_dipulihkanDiKomputerYangSama_tetapDiTempatnya()
    {
        BackupShop shop;
        shop.seedMockItems();
        QTemporaryDir flash;
        const BackupSettings target{flash.path(), {}, {}};
        QVERIFY(shop.backup.runDaily(target).ok());
        shop.clock.t = shop.clock.t.addDays(1);
        shop.sell(shop.mockCart());
        QVERIFY(shop.backup.runDaily(target).ok());
        shop.closeDb();
        QVERIFY(shop.backup.restore(flash.filePath(u"KasirStok_2026-12-23.db"_s)).ok());
        shop.reopenDb();
        QVERIFY(shop.backup.runDaily(target).value().ownFolder.isEmpty());
        QCOMPARE(shop.files(flash.path()).size(), 2);
        QVERIFY(!shop.backup.inspect(flash.filePath(u"KasirStok_2026-12-24.db"_s)).value().lastSale);
    }

    void folderTambahan_beberapaToko_semuanyaUtuh()
    {
        QTemporaryDir flash;
        const BackupSettings target{flash.path(), {}, {}};
        BackupShop shops[3];
        for (int i = 0; i < 3; ++i) {
            QVERIFY(shops[i].settings->setShop({i == 0 ? u"Toko Pusat"_s : u"Toko Cabang"_s, {}, {}, {}}).ok());
            shops[i].clock.t = shops[i].clock.t.addMSecs(i);
            shops[i].addItem(u"Barang %1"_s.arg(i), 1000);
        }
        for (int day = 0; day < 32; ++day) {
            for (auto &shop : shops) {
                const auto made = shop.backup.runDaily(target);
                QVERIFY(made.ok() && !made.value().extraWarning);
                shop.clock.t = shop.clock.t.addDays(1);
            }
        }
        const QStringList folders{flash.path(), flash.filePath(u"KasirStok Toko Cabang"_s), flash.filePath(u"KasirStok Toko Cabang 2"_s)};
        for (int i = 0; i < 3; ++i) {
            const auto files = shops[i].files(folders[i], u"KasirStok_*.db"_s);
            QCOMPARE(files.size(), 30);
            for (const auto &name : files) {
                auto copy = Database::open(folders[i] + u'/' + name);
                QVERIFY(copy.ok());
                Query q(*copy.value(), u"SELECT name FROM items"_s);
                QVERIFY(q.next());
                QCOMPARE(q.text(0), u"Barang %1"_s.arg(i));
            }
        }
    }

    void folderTambahan_namaTokoBerakhirTitik()
    {
        for (const auto &name : {u"Toko \"Jaya\"."_s, u"UD. Maju . . ."_s, u"Toko / ."_s, u"..."_s}) {
            QTemporaryDir flash;
            const BackupSettings target{flash.path(), {}, {}};
            BackupShop other;
            other.seedMockItems();
            QVERIFY(other.backup.runDaily(target).ok());
            BackupShop shop;
            shop.clock.t = shop.clock.t.addSecs(1234);
            shop.seedMockItems();
            QVERIFY(Query(*shop.db, u"INSERT INTO settings (key, value) VALUES ('shop.name', ?)"
                                     " ON CONFLICT(key) DO UPDATE SET value = excluded.value"_s, {name}).ok());
            for (int day = 0; day < 2; ++day) {
                const auto made = shop.backup.runDaily(target);
                QVERIFY(made.ok());
                QVERIFY2(!made.value().extraWarning, qPrintable(name));
                QVERIFY(QDir(made.value().ownFolder).entryList({u"KasirStok_*.db"_s}, QDir::Files).size() == day + 1);
                shop.clock.t = shop.clock.t.addDays(1);
            }
            QCOMPARE(QDir(flash.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);
        }
    }

    void folderTambahan_sedangDipegang_tidakPindahFolder()
    {
        BackupShop shop;
        shop.seedMockItems();
        QTemporaryDir flash;
        const BackupSettings target{flash.path(), {}, {}};
        QVERIFY(shop.backup.runDaily(target).ok());
        shop.clock.t = shop.clock.t.addDays(1);
        {
            const Hold antivirus(flash.filePath(u"KasirStok_2026-12-23.db"_s));
            const auto made = shop.backup.runDaily(target);
            QVERIFY(made.ok());
            QCOMPARE(made.value().extraWarning->code, ErrorCode::BackupFailed);
        }
        QCOMPARE(QDir(flash.path()).entryList(QDir::AllEntries | QDir::NoDotAndDotDot), QStringList{u"KasirStok_2026-12-23.db"_s});
        QVERIFY(!shop.backup.runDaily(target).value().extraWarning);
        QCOMPARE(shop.files(flash.path()).size(), 2);
    }

    void folderSendiri_sedangDipegang_tidakPindahFolder()
    {
        QTemporaryDir flash;
        const BackupSettings target{flash.path(), {}, {}};
        BackupShop other;
        other.seedMockItems();
        QVERIFY(other.backup.runDaily(target).ok());
        BackupShop shop;
        shop.clock.t = shop.clock.t.addSecs(1234);
        shop.seedMockItems();
        const auto own = shop.backup.runDaily(target).value().ownFolder;
        QVERIFY(!own.isEmpty());
        shop.clock.t = shop.clock.t.addDays(1);
        {
            const Hold scanner(QDir(own).filePath(u"KasirStok_2026-12-23.db"_s));
            const auto made = shop.backup.runDaily(target);
            QVERIFY(made.ok());
            QVERIFY(made.value().extraWarning);
        }
        QCOMPARE(QDir(flash.path()).entryList(QDir::Dirs | QDir::NoDotAndDotDot).size(), 1);
        QCOMPARE(shop.backup.runDaily(target).value().ownFolder, own);
    }

    void folderTambahan_fileRusakBolehDiganti()
    {
        BackupShop shop;
        shop.seedMockItems();
        QTemporaryDir flash;
        const BackupSettings target{flash.path(), {}, {}};
        QVERIFY(shop.backup.runDaily(target).ok());
        spoil(flash.filePath(u"KasirStok_2026-12-23.db"_s));
        const auto made = shop.backup.runDaily(target);
        QVERIFY(made.value().ownFolder.isEmpty());
        QVERIFY(shop.backup.inspect(flash.filePath(u"KasirStok_2026-12-23.db"_s)).ok());
    }

    void flashdisk_hurufDriveBerubah()
    {
        BackupShop shop;
        QTemporaryDir driveE, driveF;
        shop.volumes.root = driveE.path();
        const auto target = shop.backup.target(driveE.filePath(u"cadangan toko"_s));
        QCOMPARE(target.volumeSerial, u"1A2B-3C4D"_s);
        QCOMPARE(target.relativePath, u"cadangan toko"_s);
        QVERIFY(!shop.backup.runDaily(target).value().extraWarning);
        QCOMPARE(shop.files(driveE.filePath(u"cadangan toko"_s)).size(), 1);

        shop.volumes.root = driveF.path();
        QVERIFY(!shop.backup.runDaily(target).value().extraWarning);
        QCOMPARE(shop.files(driveF.filePath(u"cadangan toko"_s)).size(), 1);
    }

    void flashdisk_tidakTerpasang()
    {
        BackupShop shop;
        QTemporaryDir driveE;
        shop.volumes.root = driveE.path();
        const auto target = shop.backup.target(driveE.filePath(u"cadangan"_s));
        shop.volumes.root.clear();
        const auto made = shop.backup.runDaily(target);
        QVERIFY(made.ok());
        QCOMPARE(made.value().extraWarning->code, ErrorCode::BackupTargetMissing);
        QVERIFY(QFile::exists(made.value().path));
        QVERIFY(shop.files(driveE.filePath(u"cadangan"_s)).isEmpty());
    }

    void nomorSeriSungguhan_bolakBalik()
    {
        const Volumes real;
        const auto serial = real.serialOf(QDir::tempPath());
        QVERIFY(!serial.isEmpty());
        const auto root = real.rootOf(serial);
        QVERIFY2(QDir::tempPath().startsWith(root, Qt::CaseInsensitive), qPrintable(root));
        QCOMPARE(real.rootOf(u"0000-0000"_s), QString());
        QCOMPARE(real.serialOf(u"\\\\server\\folder"_s), QString());
    }

    void periksa_menolakYangSalah()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto code = [&](const QString &path) {
            const auto r = shop.backup.inspect(path);
            return r.ok() ? ErrorCode::Count : r.error().code;
        };
        QFile junk(shop.dir.filePath(u"acak.db"_s));
        QVERIFY(junk.open(QIODevice::WriteOnly));
        junk.write(QByteArray(5000, '\x33'));
        junk.close();
        QCOMPARE(code(junk.fileName()), ErrorCode::NotKasirStok);
        QCOMPARE(code(shop.dir.filePath(u"tidak-ada.db"_s)), ErrorCode::NotKasirStok);

        const auto damaged = shop.backup.backupTo(shop.dir.filePath(u"rusak"_s)).value();
        spoil(damaged);
        QCOMPARE(code(damaged), ErrorCode::BackupCorrupt);

        const auto future = shop.backup.backupTo(shop.dir.filePath(u"baru"_s)).value();
        {
            QFile f(future);
            QVERIFY(f.open(QIODevice::ReadWrite));
            f.seek(60);
            f.write(QByteArray("\x00\x00\x00\x63", 4));
        }
        QCOMPARE(code(future), ErrorCode::DatabaseTooNew);
    }

    void periksa_sedangDipegang_bukanFileAsing()
    {
        BackupShop shop;
        shop.seedMockItems();
        QVERIFY(shop.backup.runDaily({}).ok());
        shop.clock.t = shop.clock.t.addDays(1);
        const auto newest = shop.backup.runDaily({}).value().path;
        auto held = std::make_unique<Hold>(newest);
        QCOMPARE(shop.backup.inspect(newest).error().code, ErrorCode::BackupBusy);
        std::thread antivirus([&] {
            Sleep(1000);
            held.reset();
        });
        const auto offered = shop.backup.latestHealthy();
        antivirus.join();
        QCOMPARE(offered->path, newest);
    }

    void periksa_tidakMengubahFile()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto path = shop.backup.backupTo(shop.dir.filePath(u"m"_s)).value();
        const auto read = [&] {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };
        const auto before = read();
        QVERIFY(shop.backup.inspect(path).ok());
        QCOMPARE(read(), before);
        QCOMPARE(shop.files(shop.dir.filePath(u"m"_s)).size(), 1);
    }

    void pulihkan_kembaliPersis()
    {
        BackupShop shop;
        shop.seedMockItems();
        QVERIFY(shop.settings->setAsset(AssetKey::Qris, "gambar qris").ok());
        const auto before = shop.dump();
        const auto file = shop.backup.backupTo(shop.dir.filePath(u"m"_s)).value();
        shop.sell(shop.mockCart());
        QVERIFY(shop.dump() != before);

        shop.closeDb();
        QVERIFY(shop.backup.restore(file).ok());
        shop.reopenDb();
        QCOMPARE(shop.dump(), before);
        QCOMPARE(shop.files(shop.folder(), u"sebelum-pulih_*.db"_s).size(), 1);
        QCOMPARE(shop.number(u"SELECT count(*) FROM audit_log WHERE action = 'restore'"_s), 1);
        QVERIFY(shop.files(shop.dir.path(), u"KasirStok.db.*"_s).isEmpty());
        QVERIFY(QFile::exists(file));

        const auto safety = shop.folder() + u'/' + shop.files(shop.folder(), u"sebelum-pulih_*.db"_s).first();
        shop.closeDb();
        QVERIFY(shop.backup.restore(safety).ok());
        shop.reopenDb();
        QCOMPARE(shop.number(u"SELECT count(*) FROM sales"_s), 1);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void pulihkan_walLamaTidakIkut()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto before = shop.dump();
        const auto file = shop.backup.backupTo(shop.dir.filePath(u"m"_s)).value();

        QVERIFY(shop.exec(u"PRAGMA wal_autocheckpoint = 0"_s));
        shop.sell(shop.mockCart());
        const auto wal = shop.path() + u"-wal"_s;
        QVERIFY(QFileInfo(wal).size() > 0);
        QVERIFY(QFile::copy(wal, wal + u".simpan"_s));
        shop.closeDb();
        QFile::remove(wal);
        QVERIFY(QFile::rename(wal + u".simpan"_s, wal));

        QVERIFY(shop.backup.restore(file).ok());
        shop.reopenDb();
        QCOMPARE(shop.dump(), before);
    }

    void pulihkanGagal_dataSemulaKembali()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto file = shop.backup.backupTo(shop.dir.filePath(u"m"_s)).value();
        shop.sell(shop.mockCart());
        const auto now = shop.dump();
        shop.closeDb();

        spoil(file);
        QCOMPARE(shop.backup.restore(file).error().code, ErrorCode::BackupCorrupt);
        const auto good = shop.backup.backupTo(shop.dir.filePath(u"m2"_s)).value();
        {
            QFile held(shop.path());
            QVERIFY(held.open(QIODevice::ReadOnly));
            QCOMPARE(shop.backup.restore(good).error().code, ErrorCode::RestoreFailed);
        }
        {
            const Hold held(shop.path());
            QCOMPARE(shop.backup.restore(good).error().code, ErrorCode::RestoreFailed);
        }
        shop.reopenDb();
        QCOMPARE(shop.dump(), now);
        QVERIFY(shop.files(shop.dir.path(), u"KasirStok.db.*"_s).isEmpty());
        QVERIFY(shop.files(shop.folder(), u"rusak_*"_s).isEmpty());
    }

    void pulihkanGagalSetelahDiganti_dataSemulaKembali()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto file = shop.backup.backupTo(shop.dir.filePath(u"m"_s)).value();
        {
            auto copy = Database::open(file);
            QVERIFY(copy.ok());
            QVERIFY(Query(*copy.value(), u"CREATE TRIGGER macet BEFORE INSERT ON audit_log BEGIN SELECT RAISE(ABORT, 'macet'); END"_s).ok());
        }
        shop.sell(shop.mockCart());
        const auto now = shop.dump();
        shop.closeDb();
        QCOMPARE(shop.backup.restore(file).error().code, ErrorCode::RestoreFailed);
        shop.reopenDb();
        QCOMPARE(shop.dump(), now);
    }

    void pulihkan_databaseSekarangRusak()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto before = shop.dump();
        const auto file = shop.backup.backupTo(shop.dir.filePath(u"m"_s)).value();
        shop.closeDb();
        spoil(shop.path());
        QVERIFY(shop.backup.restore(file).ok());
        shop.reopenDb();
        QCOMPARE(shop.dump(), before);
        QCOMPARE(shop.files(shop.folder(), u"rusak_*.db"_s).size(), 1);
    }

    void pulihkan_komputerBaru()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto before = shop.dump();
        const auto file = shop.backup.backupTo(shop.dir.filePath(u"m"_s)).value();
        QTemporaryDir fresh;
        BackupService other(fresh.path(), shop.clock, shop.volumes);
        QVERIFY(other.restore(file).ok());
        QVERIFY(QFile::copy(fresh.filePath(u"KasirStok.db"_s), shop.dir.filePath(u"hasil.db"_s)));
        shop.closeDb();
        QVERIFY(QFile::remove(shop.path()));
        QVERIFY(QFile::rename(shop.dir.filePath(u"hasil.db"_s), shop.path()));
        shop.reopenDb();
        QCOMPARE(shop.dump(), before);
    }

    void pulihkan_dariDataYangBelumDitutup()
    {
        BackupShop shop;
        shop.seedMockItems();
        QVERIFY(shop.exec(u"PRAGMA wal_autocheckpoint = 0"_s));
        shop.sell(shop.mockCart());
        const auto before = shop.dump();
        QTemporaryDir flash, fresh;
        const auto chosen = flash.filePath(u"KasirStok.db"_s);
        for (const auto &suffix : {u""_s, u"-wal"_s})
            QVERIFY(QFile::copy(shop.path() + suffix, chosen + suffix));

        const auto bytes = [](const QString &path) {
            QFile f(path);
            return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
        };
        const auto main = bytes(chosen), wal = bytes(chosen + u"-wal"_s);
        QVERIFY(!wal.isEmpty());

        BackupService other(fresh.path(), shop.clock, shop.volumes);
        QCOMPARE(other.inspect(chosen).value().lastSale, std::optional(shop.clock.now()));
        QVERIFY(other.restore(chosen).ok());
        QCOMPARE(bytes(chosen), main);
        QCOMPARE(bytes(chosen + u"-wal"_s), wal);
        auto opened = Database::open(fresh.filePath(u"KasirStok.db"_s));
        QVERIFY(opened.ok());
        QCOMPARE(BackupShop::contents(*opened.value()), before);
    }

    void terputusDiTengah_dipulihkan()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto before = shop.dump();
        shop.closeDb();
        const auto old = shop.path() + u".lama"_s;
        QVERIFY(QFile::rename(shop.path(), old));
        QVERIFY(shop.backup.recoverInterrupted());
        shop.reopenDb();
        QCOMPARE(shop.dump(), before);

        shop.closeDb();
        QVERIFY(QFile::copy(shop.path(), old));
        QVERIFY(QFile::copy(shop.path(), shop.path() + u".baru"_s));
        QVERIFY(shop.backup.recoverInterrupted());
        QVERIFY(shop.files(shop.dir.path(), u"KasirStok.db.*"_s).isEmpty());
        shop.reopenDb();
        QCOMPARE(shop.dump(), before);
    }

    void terputus_sebelumSelesai_dataSemulaKembali()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto file = shop.backup.backupTo(shop.dir.filePath(u"m"_s)).value();
        shop.sell(shop.mockCart());
        const auto before = shop.dump();
        shop.closeDb();
        const auto old = shop.path() + u".lama"_s;
        QVERIFY(QFile::rename(shop.path(), old));
        QVERIFY(QFile::copy(file, shop.path()));
        {
            const Hold antivirus(old);
            QVERIFY(!shop.backup.recoverInterrupted());
        }
        QVERIFY(shop.backup.recoverInterrupted());
        shop.reopenDb();
        QCOMPARE(shop.dump(), before);
        QVERIFY(shop.files(shop.dir.path(), u"KasirStok.db.*"_s).isEmpty());
    }

    void terputus_jurnalTertinggal_dataSemulaKembali()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto file = shop.backup.backupTo(shop.dir.filePath(u"m"_s)).value();
        shop.sell(shop.mockCart());
        const auto before = shop.dump();
        shop.closeDb();
        QVERIFY(QFile::rename(shop.path(), shop.path() + u".lama"_s));
        QVERIFY(QFile::copy(file, shop.path()));
        cutPower(shop.path());
        QVERIFY(shop.backup.recoverInterrupted());
        QCOMPARE(shop.files(shop.dir.path(), u"KasirStok.db*"_s), QStringList{u"KasirStok.db"_s});
        shop.reopenDb();
        QCOMPARE(shop.dump(), before);
    }

    void terputus_jurnalFileLain_tidakMerusakDataSemula()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto file = shop.backup.backupTo(shop.dir.filePath(u"m"_s)).value();
        shop.sell(shop.mockCart());
        const auto before = shop.dump();
        shop.closeDb();
        QVERIFY(QFile::rename(shop.path(), shop.path() + u".lama"_s));
        QVERIFY(QFile::copy(file, shop.path()));
        cutPower(shop.path());
        QVERIFY(QFile::remove(shop.path()));
        QVERIFY(shop.backup.recoverInterrupted());
        QCOMPARE(shop.files(shop.dir.path(), u"KasirStok.db*"_s), QStringList{u"KasirStok.db"_s});
        shop.reopenDb();
        QCOMPARE(shop.dump(), before);
    }

    void filePendampingYatim_dihapus()
    {
        BackupShop shop;
        shop.seedMockItems();
        shop.closeDb();
        for (const auto &suffix : {u".lama-wal"_s, u".lama-shm"_s, u".baru-journal"_s}) {
            QFile file(shop.path() + suffix);
            QVERIFY(file.open(QIODevice::WriteOnly));
        }
        QVERIFY(shop.backup.recoverInterrupted());
        QCOMPARE(shop.files(shop.dir.path(), u"KasirStok.db*"_s), QStringList{u"KasirStok.db"_s});

        shop.reopenDb();
        shop.sell(shop.mockCart());
        QVERIFY(QFile::copy(shop.path() + u"-wal"_s, shop.dir.filePath(u"wal"_s)));
        shop.closeDb();
        QVERIFY(QFile::remove(shop.path()));
        QVERIFY(QFile::rename(shop.dir.filePath(u"wal"_s), shop.path() + u"-wal"_s));
        QVERIFY(shop.backup.recoverInterrupted());
        QVERIFY(shop.files(shop.dir.path(), u"KasirStok.db*"_s).isEmpty());
    }

    void sisaPemulihan_tidakMenggantikanDataBaru()
    {
        BackupShop shop;
        shop.seedMockItems();
        shop.closeDb();
        const auto old = shop.path() + u".lama"_s;
        QVERIFY(QFile::copy(shop.path(), old));
        shop.reopenDb();
        shop.sell(shop.mockCart());
        const auto now = shop.dump();
        shop.closeDb();
        {
            const Hold antivirus(shop.path());
            QVERIFY(!shop.backup.recoverInterrupted());
        }
        QVERIFY(shop.backup.recoverInterrupted());
        shop.reopenDb();
        QCOMPARE(shop.dump(), now);
        QVERIFY(shop.files(shop.folder(), u"rusak_*"_s).isEmpty());
        QVERIFY(!QFile::exists(old));
    }

    void terputus_tokoKosongTidakMenggantikanDataAsli()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto before = shop.dump();
        shop.closeDb();
        const auto old = shop.path() + u".lama"_s;
        QVERIFY(QFile::rename(shop.path(), old));
        QVERIFY(Database::open(shop.path()).ok());
        QVERIFY(shop.backup.recoverInterrupted());
        shop.reopenDb();
        QCOMPARE(shop.dump(), before);
        QVERIFY(shop.files(shop.dir.path(), u"KasirStok.db.*"_s).isEmpty());
    }

    void terputus_fileRusakTetapDisimpan()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto before = shop.dump();
        shop.closeDb();
        const auto old = shop.path() + u".lama"_s;
        QVERIFY(QFile::copy(shop.path(), old));
        spoil(old);
        QVERIFY(shop.backup.recoverInterrupted());
        QCOMPARE(shop.files(shop.folder(), u"rusak_*.db"_s).size(), 1);
        QVERIFY(!QFile::exists(old));
        shop.reopenDb();
        QCOMPARE(shop.dump(), before);
    }

    void sisaPemulihan_dataRusakKemudian_tidakKembaliKeYangLama()
    {
        BackupShop shop;
        shop.seedMockItems();
        const auto file = shop.backup.backupTo(shop.dir.filePath(u"m"_s)).value();
        shop.sell(shop.mockCart());
        shop.closeDb();
        const auto old = shop.path() + u".lama"_s;
        std::atomic<HANDLE> held = INVALID_HANDLE_VALUE;
        std::thread antivirus([&] {
            for (int i = 0; i < 20'000 && held == INVALID_HANDLE_VALUE; ++i)
                held = CreateFileW(reinterpret_cast<LPCWSTR>(old.utf16()), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        });
        QVERIFY(shop.backup.restore(file).ok());
        antivirus.join();
        QVERIFY(QFile::exists(old));
        CloseHandle(held);
        spoil(shop.path());
        QVERIFY(shop.backup.recoverInterrupted());
        QVERIFY(!Database::open(shop.path()).ok());
        QVERIFY(shop.files(shop.dir.path(), u"KasirStok.db.*"_s).isEmpty());

        QVERIFY(shop.backup.restore(file).ok());
        QVERIFY(QFile::rename(shop.path(), old));
        QVERIFY(QFile::copy(file, shop.path()));
        QVERIFY(shop.backup.recoverInterrupted());
        QVERIFY(!Database::probe(shop.path()).value().madeAt);
    }

    void pembaruan_mencadangkanDulu()
    {
        BackupShop shop;
        shop.seedMockItems();
        shop.closeDb();
        auto migrations = builtinMigrations();
        migrations << Migration{3, u"CREATE TABLE baru(x INTEGER);"_s};
        const auto before = [&](const QString &path, int from) -> Result<void> {
            const auto saved = shop.backup.backupBeforeUpgrade(path, from);
            return saved.ok() ? Result<void>() : saved.error();
        };
        QVERIFY(Database::open(shop.path(), before, migrations).ok());
        const auto saved = shop.folder() + u"/sebelum-pembaruan_v2_2026-12-23.db"_s;
        const auto info = shop.backup.inspect(saved);
        QVERIFY(info.ok());
        QCOMPARE(info.value().schemaVersion, 2);
    }

    void fileBaruDipegangSebentar_cadanganTetapJadi()
    {
        BackupShop shop;
        shop.seedMockItems();
        QTemporaryDir other;
        std::atomic<int> grabbed = 0;
        // kalau komputernya sibuk, filenya bisa tidak sempat terpegang
        for (int attempt = 0; attempt < 30 && grabbed == 0; ++attempt) {
            std::atomic<bool> stop = false;
            std::vector<std::thread> watchers;
            for (const auto &path : {shop.folder() + u"/KasirStok_2026-12-23.db.tmp"_s, other.filePath(u"KasirStok_2026-12-23.db.tmp"_s)}) {
                watchers.emplace_back([&, path] {
                    while (!stop) {
                        const auto file = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
                        if (file == INVALID_HANDLE_VALUE) {
                            Sleep(0);
                            continue;
                        }
                        ++grabbed;
                        Sleep(120);
                        CloseHandle(file);
                        return;
                    }
                });
            }
            const auto done = shop.backup.runDaily({other.path(), {}, {}});
            stop = true;
            for (auto &watcher : watchers)
                watcher.join();
            QVERIFY2(done.ok(), done.ok() ? "" : qPrintable(done.error().detail));
            QVERIFY(!done.value().extraWarning);
            QVERIFY(shop.backup.inspect(done.value().path).ok());
        }
        QVERIFY(grabbed > 0);
        QVERIFY(shop.backup.inspect(other.filePath(u"KasirStok_2026-12-23.db"_s)).ok());
    }

    void databaseRusak_ditawarkanCadangan()
    {
        BackupShop shop;
        shop.seedMockItems();
        QVERIFY(!shop.backup.latestHealthy());
        QVERIFY(shop.backup.runDaily({}).ok());
        shop.clock.t = shop.clock.t.addDays(1);
        const auto newest = shop.backup.runDaily({}).value().path;
        QCOMPARE(shop.backup.latestHealthy()->path, newest);
        spoil(newest);
        QCOMPARE(shop.backup.latestHealthy()->path, shop.folder() + u"/KasirStok_2026-12-23.db"_s);
    }

    void jamKembaliKeTanggalLama_cadanganBasiTidakDitawarkan()
    {
        BackupShop shop;
        shop.seedMockItems();
        const QDateTime reset({2015, 1, 1}, {0, 1});
        shop.clock.t = reset;
        QVERIFY(shop.backup.runDaily({}).ok());
        shop.clock.t = QDateTime({2031, 1, 1}, {8, 0});
        QVERIFY(shop.backup.runDaily({}).ok());
        QStringList real;
        for (int day = 23; day <= 25; ++day) {
            shop.clock.t = QDateTime({2026, 12, day}, {20, 0});
            shop.sell(shop.cart({{"mi", 1000}}));
            real << shop.backup.runDaily({}).value().path;
        }
        shop.clock.t = reset.addSecs(60);
        QCOMPARE(shop.backup.latestHealthy()->path, real.last());
        spoil(real.last());
        QCOMPARE(shop.backup.latestHealthy()->path, real[1]);
    }

    void cadangkan_selagiAplikasiMenulis()
    {
        BackupShop shop;
        shop.seedMockItems();
        Transaction open(*shop.db);
        QVERIFY(shop.exec(u"INSERT INTO settings(key, value) VALUES ('belum', 'selesai')"_s));
        const auto made = shop.backup.runDaily({});
        QVERIFY(made.ok());
        auto copy = Database::open(made.value().path);
        Query q(*copy.value(), u"SELECT count(*) FROM settings WHERE key = 'belum'"_s);
        QVERIFY(q.next());
        QCOMPARE(q.i64(0), 0);
    }
};

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    TstBackup test;
    return runPart(&test, argc, argv);
}
#include "tst_backup.moc"
