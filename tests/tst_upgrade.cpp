// Data dan cadangan dari versi 0.1 dibuka oleh versi ini.
#include "app/appcontext.h"
#include "core/backup.h"
#include "support.h"

#include <QSqlDatabase>
#include <QSqlQuery>
#include <QSqlRecord>
#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

qint64 number(const Database &db, const QString &sql)
{
    Query q(db, sql);
    return q.next() ? q.i64(0) : -1;
}

// Dibaca langsung, tanpa kode aplikasi, supaya file versi lama tidak ikut diperbarui.
QVariant raw(const QString &path, const QString &sql)
{
    QVariant value;
    {
        auto db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"mentah"_s);
        db.setDatabaseName(path);
        if (db.open()) {
            QSqlQuery q(db);
            if (q.exec(sql) && q.next())
                value = q.value(0);
        }
    }
    QSqlDatabase::removeDatabase(u"mentah"_s);
    return value;
}

// Semua baris tabel versi 1, untuk memastikan tidak ada yang tersentuh.
QStringList oldRows(const QString &path)
{
    QStringList rows;
    {
        auto db = QSqlDatabase::addDatabase(u"QSQLITE"_s, u"mentah"_s);
        db.setDatabaseName(path);
        if (!db.open())
            return {};
        for (const auto &table : {u"settings"_s, u"users"_s, u"categories"_s, u"items"_s, u"item_units"_s, u"sales"_s, u"sale_lines"_s,
                                  u"payments"_s, u"voids"_s, u"stock_moves"_s, u"drafts"_s, u"audit_log"_s}) {
            QSqlQuery q(db);
            q.exec(u"SELECT * FROM "_s + table);
            while (q.next()) {
                QStringList cells{table};
                for (int i = 0; i < q.record().count(); ++i)
                    cells << (q.isNull(i) ? u"NULL"_s : QString::fromLatin1(q.value(i).toByteArray().toHex()));
                rows << cells.join(u'|');
            }
        }
    }
    QSqlDatabase::removeDatabase(u"mentah"_s);
    return rows;
}

QList<Migration> onlyFirst()
{
    return {builtinMigrations().first()};
}

} // namespace

class TstUpgrade : public QObject
{
    Q_OBJECT
private slots:
    void skemaPertama_tidakPernahBerubah()
    {
        // Toko yang sudah berjalan dibuat dengan susunan ini. Mengubahnya berarti toko baru dan toko lama berbeda.
        const auto shapes = [](const QString &path) {
            QStringList list;
            auto db = Database::open(path, {}, onlyFirst());
            if (!db.ok())
                return list;
            Query q(*db.value(), u"SELECT type || ' ' || name || ' ' || sql FROM sqlite_master WHERE sql IS NOT NULL ORDER BY type, name"_s);
            while (q.next())
                list << q.text(0).simplified();
            return list;
        };
        OldShop old;
        QTemporaryDir dir;
        const auto expected = shapes(old.path);
        QVERIFY(expected.size() > 25);
        QCOMPARE(shapes(dir.filePath(u"baru.db"_s)), expected);
    }

    void data01_terbukaUtuh()
    {
        OldShop old;
        const auto before = oldRows(old.path);
        QVERIFY(before.size() > 100);
        {
            auto opened = Database::open(old.path);
            QVERIFY(opened.ok());
            const auto &db = *opened.value();
            QCOMPARE(number(db, u"PRAGMA user_version"_s), 2);
            QCOMPARE(number(db, u"SELECT count(*) FROM items"_s), 24);
            QCOMPARE(number(db, u"SELECT count(*) FROM sales"_s), 5);
            QCOMPARE(number(db, u"SELECT sum(total) FROM sales WHERE id NOT IN (SELECT sale_id FROM voids)"_s), 481'000);
            QCOMPARE(number(db, u"SELECT count(*) FROM drafts WHERE held = 1"_s), 1);
            QCOMPARE(number(db, u"SELECT (SELECT count(*) FROM cash_moves) + (SELECT count(*) FROM debt_entries) + (SELECT count(*) FROM returns)"
                                " + (SELECT count(*) FROM return_lines) + (SELECT count(*) FROM shifts) + (SELECT count(*) FROM customers)"_s),
                     0);
        }
        QCOMPARE(oldRows(old.path), before);
    }

    void dicadangkanDulu()
    {
        OldShop old;
        QList<int> versions;
        qint64 seenVersion = 0, seenSales = 0;
        const auto before = [&](const QString &path, int from) -> Result<void> {
            versions << from;
            seenVersion = raw(path, u"PRAGMA user_version"_s).toLongLong();
            seenSales = raw(path, u"SELECT count(*) FROM sales"_s).toLongLong();
            return {};
        };
        QVERIFY(Database::open(old.path, before).ok());
        QVERIFY(Database::open(old.path, before).ok()); // sudah baru, tidak dicadangkan lagi
        QCOMPARE(versions, QList<int>{1});
        QCOMPARE(seenVersion, 1);
        QCOMPARE(seenSales, 5);
    }

    void gagalDiTengah_tetapVersi1()
    {
        OldShop old;
        const auto before = oldRows(old.path);
        auto migrations = builtinMigrations();
        QCOMPARE(migrations.size(), 2);
        migrations[1].sql += u"\nCREATE TABEL salah(x);"_s;
        const auto opened = Database::open(old.path, {}, migrations);
        QVERIFY(!opened.ok());
        QCOMPARE(opened.error().code, ErrorCode::SaveFailed);
        QCOMPARE(raw(old.path, u"PRAGMA user_version"_s).toInt(), 1);
        QCOMPARE(raw(old.path, u"SELECT count(*) FROM sqlite_master WHERE name = 'cash_moves'"_s).toInt(), 0);
        QCOMPARE(oldRows(old.path), before);
        QVERIFY(Database::open(old.path).ok()); // dan masih bisa diperbarui sesudahnya
    }

    void cadangan01_dikenali()
    {
        OldShop old;
        const auto info = Database::probe(old.path);
        QVERIFY2(info.ok(), info.ok() ? "" : qPrintable(info.error().detail));
        QCOMPARE(info.value().version, 1);
        QCOMPARE(info.value().itemCount, 24);
        QVERIFY(info.value().hasOwner);
        QCOMPARE(info.value().shopName, u"Toko Berkah"_s);
        QVERIFY(info.value().history > 0);
        QCOMPARE(Database::history(old.path), std::optional(info.value().history));

        FixedClock clock;
        const Volumes volumes;
        QTemporaryDir elsewhere;
        const BackupService backup(elsewhere.path(), clock, volumes);
        const auto inspected = backup.inspect(old.path);
        QVERIFY(inspected.ok());
        QCOMPARE(inspected.value().schemaVersion, 1);
    }

    void cadangan01_dipulihkan()
    {
        OldShop old;
        QTemporaryDir dir;
        auto opened = AppContext::open(dir.path(), std::make_unique<FixedClock>(), 1000);
        QVERIFY(opened.ok());
        auto &context = *opened.value();
        NewShop shop;
        shop.info.name = u"Toko Baru"_s;
        shop.ownerName = u"Pak Budi"_s;
        shop.ownerPin = u"9999"_s;
        shop.recoveryCode = AuthService::newRecoveryCode();
        shop.categories = defaultCategories();
        QVERIFY(context.createShop(shop).ok());

        const auto restored = context.restore(old.path);
        QVERIFY2(restored.ok(), restored.ok() ? "" : qPrintable(errorText(restored.error()) + restored.error().detail));
        QCOMPARE(number(context.db(), u"PRAGMA user_version"_s), 2);
        QCOMPARE(context.sales().list(u"2026-12-23"_s).size(), 5);
        QCOMPARE(context.settings().shop().name, u"Toko Berkah"_s);
        QVERIFY(context.auth().verifyOwner(u"1234"_s).ok());
        QCOMPARE(raw(old.path, u"PRAGMA user_version"_s).toInt(), 1); // file cadangannya sendiri tidak berubah
    }

    void cadangan01_lanjutanTokoIni()
    {
        OldShop old;
        const auto copy = old.dir.filePath(u"lama.db"_s);
        QVERIFY(QFile::copy(old.path, copy));
        auto db = Database::open(old.path).take();
        QVERIFY(Database::continues(copy, old.path)); // yang diperbarui adalah lanjutan cadangannya

        QVERIFY(Query(*db, u"INSERT INTO cash_moves(at, day, kind, amount, user_id) VALUES (1, '2026-12-23', 2, 5000, 1)"_s).ok());
        QVERIFY(Database::continues(copy, old.path));
        QVERIFY(!Database::continues(old.path, copy)); // cadangan lama tidak memuat uang masuk itu
    }

    void uangDanKasbonSaja_terhitungPerubahan()
    {
        OldShop old;
        auto db = Database::open(old.path).take();
        const auto start = Database::history(old.path).value();
        QVERIFY(Query(*db, u"INSERT INTO cash_moves(at, day, kind, amount, user_id) VALUES (1, '2026-12-23', 2, 5000, 1)"_s).ok());
        const auto afterCash = Database::history(old.path).value();
        QVERIFY(afterCash > start);
        QVERIFY(Query(*db, u"INSERT INTO customers(id, name, name_key, created_at) VALUES (1, 'Bu Ani', 'bu ani', 1)"_s).ok());
        QVERIFY(Query(*db, u"INSERT INTO debt_entries(customer_id, at, day, kind, amount, user_id) VALUES (1, 1, '2026-12-23', 5, 60000, 1)"_s).ok());
        QVERIFY(Database::history(old.path).value() > afterCash);
        QCOMPARE(Database::probe(old.path).value().history, Database::history(old.path).value());

        // Dua salinan yang berpisah jalan: baris terakhirnya bernomor sama, tapi kejadiannya lain.
        const auto fork = old.dir.filePath(u"cabang.db"_s);
        QVERIFY(Database::snapshot(old.path, fork, 0).ok());
        QVERIFY(Database::continues(fork, old.path));
        {
            auto other = Database::open(fork).take();
            QVERIFY(Query(*other, u"INSERT INTO debt_entries(customer_id, at, day, kind, amount, user_id) VALUES (1, 77, '2026-12-23', 1, -10000, 1)"_s).ok());
        }
        QVERIFY(Query(*db, u"INSERT INTO debt_entries(customer_id, at, day, kind, amount, user_id) VALUES (1, 88, '2026-12-23', 1, -20000, 1)"_s).ok());
        QVERIFY(!Database::continues(fork, old.path));
    }

    void bukuTidakBisaDiubah_data()
    {
        QTest::addColumn<QString>("sql");
        for (const auto &table : {"returns", "return_lines", "debt_entries", "cash_moves"}) {
            QTest::addRow("ubah %s", table) << u"UPDATE %1 SET id = id"_s.arg(QLatin1StringView(table));
            QTest::addRow("hapus %s", table) << u"DELETE FROM %1"_s.arg(QLatin1StringView(table));
        }
        QTest::newRow("ubah kasir yang sudah tutup") << u"UPDATE shifts SET counted = 1 WHERE id = 1"_s;
        QTest::newRow("buka lagi kasir yang sudah tutup") << u"UPDATE shifts SET is_open = 1 WHERE id = 1"_s;
        QTest::newRow("ubah modal awal") << u"UPDATE shifts SET opening = 1 WHERE id = 2"_s;
        QTest::newRow("tutup tanpa hitungan") << u"UPDATE shifts SET is_open = NULL WHERE id = 2"_s;
        QTest::newRow("hapus kasir") << u"DELETE FROM shifts WHERE id = 2"_s;
        QTest::newRow("dua kasir terbuka") << u"INSERT INTO shifts(is_open, opened_at, opened_day, opened_by, opening) VALUES (1, 1, 'x', 1, 0)"_s;
        QTest::newRow("hapus pelanggan") << u"DELETE FROM customers"_s;
        QTest::newRow("nama pelanggan kembar") << u"INSERT INTO customers(name, name_key, created_at) VALUES ('BU ANI', 'bu ani', 1)"_s;
        QTest::newRow("dua kasbon untuk satu transaksi")
            << u"INSERT INTO debt_entries(customer_id, at, day, kind, amount, sale_id, user_id) VALUES (1, 1, 'x', 0, 1, 1, 1)"_s;
        QTest::newRow("retur yang jumlahnya tidak cocok")
            << u"INSERT INTO returns(sale_id, at, day, user_id, approved_by, reason, note, total, to_debt, to_cash, to_transfer)"
               " VALUES (1, 1, 'x', 1, 1, 0, '', 100, 0, 99, 0)"_s;
    }

    void bukuTidakBisaDiubah()
    {
        QFETCH(QString, sql);
        OldShop old;
        auto db = Database::open(old.path).take();
        for (const auto &fill :
             {u"INSERT INTO customers(id, name, name_key, created_at) VALUES (1, 'Bu Ani', 'bu ani', 1)"_s,
              u"INSERT INTO shifts(id, is_open, opened_at, opened_day, opened_by, opening, closed_at, closed_by, expected, counted)"
               " VALUES (1, NULL, 1, 'x', 1, 0, 2, 1, 0, 0)"_s,
              u"INSERT INTO shifts(id, is_open, opened_at, opened_day, opened_by, opening) VALUES (2, 1, 1, 'x', 1, 0)"_s,
              u"INSERT INTO returns(id, sale_id, at, day, user_id, approved_by, reason, note, total, to_debt, to_cash, to_transfer)"
               " VALUES (1, 1, 1, 'x', 1, 1, 0, '', 100, 0, 100, 0)"_s,
              u"INSERT INTO return_lines(return_id, sale_line_id, base_qty, amount, cost) VALUES (1, 1, 1000, 100, 50)"_s,
              u"INSERT INTO debt_entries(customer_id, at, day, kind, amount, sale_id, user_id) VALUES (1, 1, 'x', 0, 100, 1, 1)"_s,
              u"INSERT INTO cash_moves(shift_id, at, day, kind, amount, user_id) VALUES (2, 1, 'x', 2, 100, 1)"_s}) {
            const Query q(*db, fill);
            QVERIFY2(q.ok(), qPrintable(q.error()));
        }
        QVERIFY(!Query(*db, sql).ok());
    }

    void versi01_menolakData02()
    {
        OldShop old;
        QVERIFY(Database::open(old.path).ok());
        const auto before = raw(old.path, u"SELECT count(*) FROM sqlite_master"_s);
        const auto opened = Database::open(old.path, {}, onlyFirst());
        QVERIFY(!opened.ok());
        QCOMPARE(opened.error().code, ErrorCode::DatabaseTooNew);
        QCOMPARE(raw(old.path, u"PRAGMA user_version"_s).toInt(), 2);
        QCOMPARE(raw(old.path, u"SELECT count(*) FROM sqlite_master"_s), before);
    }
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    TstUpgrade test;
    return QTest::qExec(&test, argc, argv);
}
#include "tst_upgrade.moc"
