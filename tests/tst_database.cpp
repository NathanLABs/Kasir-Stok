#include "core/database.h"
#include "core/errors.h"
#include "support.h"

#include <QFile>
#include <QRandomGenerator>
#include <QSqlDatabase>
#include <QSqlError>
#include <QSqlQuery>
#include <QTest>

#include <thread>

#include <windows.h>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

qint64 pragma(const Database &db, const QString &name)
{
    Query q(db, u"PRAGMA "_s + name);
    return q.next() ? q.i64(0) : -1;
}

QString pragmaText(const Database &db, const QString &name)
{
    Query q(db, u"PRAGMA "_s + name);
    return q.next() ? q.text(0) : QString();
}

// Menulis lewat SQLite langsung, seperti program lain.
void foreignDatabase(const QString &path, const QStringList &statements)
{
    {
        auto raw = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"asing"_s);
        raw.setDatabaseName(path);
        QVERIFY(raw.open());
        for (const auto &sql : statements) {
            QSqlQuery q(raw);
            QVERIFY2(q.exec(sql), qPrintable(q.lastError().text()));
        }
        raw.close();
    }
    QSqlDatabase::removeDatabase(u"asing"_s);
}

QByteArray content(const QString &path)
{
    QFile f(path);
    return f.open(QIODevice::ReadOnly) ? f.readAll() : QByteArray();
}

} // namespace

class TstDatabase : public QObject
{
    Q_OBJECT
private slots:
    void bukaBaru_pengaturanAman()
    {
        QTemporaryDir dir;
        auto db = Database::open(dir.filePath(u"a.db"_s));
        QVERIFY2(db.ok(), db.ok() ? "" : qPrintable(db.error().detail));
        QCOMPARE(pragma(*db.value(), u"application_id"_s), 0x4B535431);
        QCOMPARE(pragma(*db.value(), u"user_version"_s), 2);
        QCOMPARE(pragmaText(*db.value(), u"journal_mode"_s), u"wal"_s);
        QCOMPARE(pragma(*db.value(), u"synchronous"_s), 2);
        QCOMPARE(pragma(*db.value(), u"foreign_keys"_s), 1);
    }

    void bukaLagi_dataMasihAda()
    {
        TestShop shop;
        QVERIFY(shop.exec(u"INSERT INTO settings(key, value) VALUES ('uji', '1')"_s));
        shop.closeDb();
        shop.reopenDb();
        QCOMPARE(shop.number(u"SELECT value FROM settings WHERE key = 'uji'"_s), 1);
    }

    void stokMinus_ditolakDatabase()
    {
        TestShop shop;
        QVERIFY(shop.exec(u"INSERT INTO categories(id, name, color, sort) VALUES (1, 'Sembako', 0, 0)"_s));
        QVERIFY(shop.exec(u"INSERT INTO items(id, name, name_key, category_id, kind, stock_qty, created_at)"
                          " VALUES (1, 'Mi', 'mi', 1, 0, 1000, 0)"_s));
        QVERIFY(!shop.exec(u"UPDATE items SET stock_qty = stock_qty - 2000 WHERE id = 1"_s));
        QCOMPARE(shop.number(u"SELECT stock_qty FROM items WHERE id = 1"_s), 1000);
    }

    void catatanTidakBisaDiubah()
    {
        TestShop shop;
        for (const auto &sql :
             {u"INSERT INTO users(id, name, role, pin_hash, pin_salt, pin_rounds) VALUES (1, 'A', 1, x'00', x'00', 1)"_s,
              u"INSERT INTO categories(id, name, color, sort) VALUES (1, 'K', 0, 0)"_s,
              u"INSERT INTO items(id, name, name_key, category_id, kind, created_at) VALUES (1, 'Mi', 'mi', 1, 0, 0)"_s,
              u"INSERT INTO sales(id, token, day, number, created_at, user_id, subtotal, discount, total)"
              " VALUES (1, 't', '2026-12-23', 1, 0, 1, 10, 0, 10)"_s,
              u"INSERT INTO sale_lines(id, sale_id, position, item_id, item_name, kind, unit_name, unit_factor, qty,"
              " base_qty, unit_price, amount, discount_share, cost) VALUES (1, 1, 0, 1, 'Mi', 0, 'pcs', 1000, 1, 1, 10, 10, 0, 5)"_s,
              u"INSERT INTO payments(id, sale_id, method, amount, tendered, change) VALUES (1, 1, 0, 10, 10, 0)"_s,
              u"INSERT INTO voids(sale_id, at, day, user_id, approved_by, reason, note, refund_method)"
              " VALUES (1, 0, '2026-12-23', 1, 1, 0, '', 0)"_s,
              u"INSERT INTO stock_moves(id, item_id, at, day, kind, qty, value, balance_qty, balance_value, user_id)"
              " VALUES (1, 1, 0, '2026-12-23', 0, 1, 1, 1, 1, 1)"_s})
            QVERIFY2(shop.exec(sql), qPrintable(sql));

        const QList<std::pair<QString, QString>> tables{{u"sales"_s, u"total"_s},
                                                        {u"sale_lines"_s, u"cost"_s},
                                                        {u"payments"_s, u"change"_s},
                                                        {u"voids"_s, u"reason"_s},
                                                        {u"stock_moves"_s, u"note"_s}};
        for (const auto &[table, column] : tables) {
            QVERIFY2(!shop.exec(u"UPDATE %1 SET %2 = %2"_s.arg(table, column)), qPrintable(table));
            QVERIFY2(!shop.exec(u"DELETE FROM %1"_s.arg(table)), qPrintable(table));
            QCOMPARE(shop.number(u"SELECT count(*) FROM %1"_s.arg(table)), 1);
        }
    }

    void teksKosong_bukanNull()
    {
        TestShop shop;
        QVERIFY(Query(*shop.db, u"INSERT INTO settings(key, value) VALUES (?, ?)"_s, {u"a"_s, QString()}).ok());
        QCOMPARE(shop.number(u"SELECT count(*) FROM settings WHERE value = ''"_s), 1);
        const Query none(*shop.db, u"INSERT INTO settings(key, value) VALUES (?, ?)"_s,
                         {u"b"_s, QVariant(QMetaType(QMetaType::QString))});
        QVERIFY(!none.ok()); // NULL yang disengaja tetap NULL
    }

    void transaksiTanpaCommit_dibatalkan()
    {
        TestShop shop;
        {
            Transaction t(*shop.db);
            QVERIFY(t.active());
            QVERIFY(shop.exec(u"INSERT INTO settings(key, value) VALUES ('a', '1')"_s));
        }
        QCOMPARE(shop.number(u"SELECT count(*) FROM settings"_s), 0);
        {
            Transaction t(*shop.db);
            QVERIFY(shop.exec(u"INSERT INTO settings(key, value) VALUES ('a', '1')"_s));
            QVERIFY(t.commit());
        }
        QCOMPARE(shop.number(u"SELECT count(*) FROM settings"_s), 1);
    }

    void transaksiBersarang_satuGagalSemuaBatal()
    {
        TestShop shop;
        const auto put = [&](const char *key) {
            return shop.exec(u"INSERT INTO settings(key, value) VALUES ('%1', '1')"_s.arg(QLatin1StringView(key)));
        };
        {
            Transaction outer(*shop.db);
            QVERIFY(put("a"));
            {
                Transaction inner(*shop.db);
                QVERIFY(put("b"));
                QVERIFY(inner.commit());
            }
            QVERIFY(outer.commit());
        }
        QCOMPARE(shop.number(u"SELECT count(*) FROM settings"_s), 2);
        {
            Transaction outer(*shop.db);
            QVERIFY(put("c"));
            {
                Transaction inner(*shop.db);
                QVERIFY(put("d"));
            }
            QVERIFY(!outer.commit());
        }
        QCOMPARE(shop.number(u"SELECT count(*) FROM settings"_s), 2);
        QVERIFY(put("e")); // tidak ada transaksi yang tertinggal
        QCOMPARE(shop.number(u"SELECT count(*) FROM settings"_s), 3);
    }

    // Kalau transaksinya tidak bisa dimulai, perintah di dalamnya tidak boleh tersimpan satu per satu.
    void transaksiTidakBisaDimulai_semuanyaDitolak()
    {
        TestShop shop;
        QVERIFY(shop.exec(u"PRAGMA busy_timeout = 50"_s));
        auto other = Database::open(shop.path()); // program lain memegang kunci tulisnya
        QVERIFY(other.ok());
        auto blocker = std::make_unique<Transaction>(*other.value());
        QVERIFY(blocker->active());
        const auto insert = u"INSERT INTO settings(key, value) VALUES ('uji', '1')"_s;
        {
            Transaction transaction(*shop.db);
            QVERIFY(!transaction.active());
            blocker.reset(); // kuncinya lepas di tengah jalan
            QVERIFY(!shop.exec(insert));
            QVERIFY(!transaction.commit());
        }
        QCOMPARE(shop.number(u"SELECT count(*) FROM settings WHERE key = 'uji'"_s), 0);
        QVERIFY(shop.exec(insert)); // sesudahnya biasa lagi
    }

    void versiLebihBaru_ditolak()
    {
        TestShop shop;
        shop.closeDb();
        foreignDatabase(shop.path(), {u"PRAGMA user_version = 99"_s});
        auto db = Database::open(shop.path());
        QVERIFY(!db.ok());
        QCOMPARE(db.error().code, ErrorCode::DatabaseTooNew);
    }

    void fileAsing_ditolak()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath(u"lain.db"_s);
        foreignDatabase(path, {u"CREATE TABLE catatan(isi TEXT)"_s});
        const auto before = content(path);
        auto db = Database::open(path);
        QVERIFY(!db.ok());
        QCOMPARE(db.error().code, ErrorCode::NotKasirStok);
        QCOMPARE(content(path), before);
    }

    void fileRusak_dikenali()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath(u"rusak.db"_s);
        QByteArray junk(4096, Qt::Uninitialized);
        for (auto &c : junk)
            c = char(QRandomGenerator::global()->bounded(256));
        QFile f(path);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(junk);
        f.close();
        auto db = Database::open(path);
        QVERIFY(!db.ok());
        QCOMPARE(db.error().code, ErrorCode::DatabaseCorrupt);
        QCOMPARE(content(path), junk);
    }

    void halamanRusak_dikenali()
    {
        TestShop shop;
        for (int i = 0; i < 2000; ++i)
            QVERIFY(shop.exec(u"INSERT INTO settings(key, value) VALUES ('k%1', '%2')"_s.arg(i).arg(QString(80, u'x'))));
        shop.closeDb();
        QFile f(shop.path());
        QVERIFY(f.open(QIODevice::ReadWrite));
        QVERIFY(f.size() > 100000);
        f.seek(f.size() / 2);
        f.write(QByteArray(20000, '\x7f'));
        f.close();
        auto db = Database::open(shop.path());
        QVERIFY(!db.ok());
        QCOMPARE(db.error().code, ErrorCode::DatabaseCorrupt);
    }

    void folderTidakAda_pesanLain()
    {
        QTemporaryDir dir;
        auto db = Database::open(dir.filePath(u"tidak/ada/x.db"_s));
        QVERIFY(!db.ok());
        QCOMPARE(db.error().code, ErrorCode::DatabaseUnavailable);
    }

    // Windows sedang menyalin filenya, misalnya ke flashdisk: filenya hanya boleh dibaca. SQLite tetap mau membukanya,
    // tetapi sesudah itu tidak ada yang bisa disimpan.
    void sedangDisalinProgramLain_ditunggu()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath(u"toko.db"_s);
        QVERIFY(Database::open(path).ok());
        const auto hold = [&] {
            const auto file = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
            if (file == INVALID_HANDLE_VALUE)
                qFatal("Tidak bisa memegang filenya");
            return file;
        };
        {
            const auto file = hold();
            std::thread copying([file] {
                Sleep(400);
                CloseHandle(file);
            });
            const auto db = Database::open(path);
            copying.join();
            QVERIFY(db.ok());
            const Query saved(*db.value(), u"INSERT INTO settings (key, value) VALUES ('uji', '1')"_s);
            QVERIFY2(saved.ok(), qPrintable(saved.error()));
        }
        const auto file = hold();
        const auto db = Database::open(path);
        CloseHandle(file);
        QVERIFY(!db.ok());
        QCOMPARE(db.error().code, ErrorCode::DatabaseUnavailable); // "Tutup program lain yang memakainya", bukan "Cek ruang disk"
    }

    void bertandaBacaSaja_tetapBisaDisimpan()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath(u"toko.db"_s);
        QVERIFY(Database::open(path).ok());
        QVERIFY(SetFileAttributesW(reinterpret_cast<LPCWSTR>(path.utf16()), FILE_ATTRIBUTE_READONLY));
        const auto db = Database::open(path);
        QVERIFY(db.ok());
        QVERIFY(Query(*db.value(), u"INSERT INTO settings (key, value) VALUES ('uji', '1')"_s).ok());
    }

    void migrasi_cadanganDuluLaluSekaliJalan()
    {
        TestShop shop;
        QVERIFY(shop.exec(u"INSERT INTO settings(key, value) VALUES ('a', '1')"_s));
        shop.closeDb();
        auto migrations = builtinMigrations();
        migrations << Migration{3, u"CREATE TABLE baru(x INTEGER);\nINSERT INTO baru VALUES (7);"_s};
        int calls = 0;
        const auto before = [&](const QString &path, int from) -> Result<void> {
            ++calls;
            [&] {
                QCOMPARE(path, shop.path());
                QCOMPARE(from, 2);
            }();
            return {};
        };
        {
            auto db = Database::open(shop.path(), before, migrations);
            QVERIFY(db.ok());
            QCOMPARE(pragma(*db.value(), u"user_version"_s), 3);
            Query q(*db.value(), u"SELECT x FROM baru"_s);
            QVERIFY(q.next());
            QCOMPARE(q.i64(0), 7);
        }
        QVERIFY(Database::open(shop.path(), before, migrations).ok());
        QCOMPARE(calls, 1);
    }

    void migrasi_databaseBaruTidakDicadangkan()
    {
        QTemporaryDir dir;
        int calls = 0;
        QVERIFY(Database::open(dir.filePath(u"a.db"_s), [&](const QString &, int) -> Result<void> {
                    ++calls;
                    return {};
                }).ok());
        QCOMPARE(calls, 0);
    }

    void migrasi_batalKalauCadanganGagal()
    {
        TestShop shop;
        shop.closeDb();
        auto migrations = builtinMigrations();
        migrations << Migration{3, u"CREATE TABLE baru(x INTEGER);"_s};
        auto db = Database::open(
            shop.path(), [](const QString &, int) -> Result<void> { return ErrorCode::BackupFailed; }, migrations);
        QVERIFY(!db.ok());
        QCOMPARE(db.error().code, ErrorCode::BackupFailed);
        shop.reopenDb();
        QCOMPARE(pragma(*shop.db, u"user_version"_s), 2);
    }

    void migrasiGagal_tetapVersiLama()
    {
        TestShop shop;
        shop.closeDb();
        auto migrations = builtinMigrations();
        migrations << Migration{3, u"CREATE TABLE baru(x INTEGER);\nCREATE TABEL salah(x);"_s};
        auto db = Database::open(shop.path(), {}, migrations);
        QVERIFY(!db.ok());
        shop.reopenDb();
        QCOMPARE(pragma(*shop.db, u"user_version"_s), 2);
        QCOMPARE(shop.number(u"SELECT count(*) FROM sqlite_master WHERE name = 'baru'"_s), 0);
    }

    void setiapKesalahan_punyaTeks()
    {
        QSet<QString> seen;
        for (int i = 0; i < int(ErrorCode::Count); ++i) {
            const auto text = errorText({ErrorCode(i), {u"SATU"_s, u"DUA"_s}, {}});
            QVERIFY2(!text.isEmpty(), qPrintable(QString::number(i)));
            QVERIFY2(!text.contains(u'%'), qPrintable(text));
            QVERIFY2(!seen.contains(text), qPrintable(text));
            seen << text;
        }
        // Isi dari pengguna yang memuat %2 tidak ikut diganti.
        QCOMPARE(errorText({ErrorCode::OutOfStock, {u"Kapas 100%2"_s, u"3 pcs"_s}, {}}), u"Stok Kapas 100%2 tinggal 3 pcs."_s);
    }
};

QTEST_GUILESS_MAIN(TstDatabase)
#include "tst_database.moc"
