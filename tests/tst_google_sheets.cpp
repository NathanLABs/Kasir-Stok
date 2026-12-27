#include "app/backupscheduler.h"
#include "app/google/googlesheets.h"
#include "core/reporttables.h"
#include "fakegoogle.h"
#include "uisupport.h"

#include <QFile>
#include <QNetworkProxy>
#include <QRandomGenerator>
#include <QSignalSpy>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

struct GoogleShop : FakeGoogle, UiShop
{
    explicit GoogleShop(bool signedIn = true)
    {
        google = config();
        time = [this] { return clock->t; };
        if (signedIn)
            remember();
        reopenAll();
    }
    void remember()
    {
        const auto saved = TokenStore(dir.filePath(u"google.dat"_s)).save({signedInAs(account), account, clock->t, config().clientId});
        QVERIFY(saved.ok());
    }
    void reopenAll()
    {
        reopen();
        g().setPace(1);
        g().setBrowser([this](const QUrl &url) { return browse(url); });
    }
    GoogleSheets &g() { return context->google(); }
    double revenueIn(const char *month)
    {
        for (const auto &file : files) {
            if (!file.trashed && file.title.startsWith(u"Laporan "_s + QString::fromLatin1(month)))
                return file.sheet(u"Ringkasan"_s)->number(4, 1);
        }
        return -1;
    }
    void day(const QDate &date, const char *key, Milli qty)
    {
        clock->t = QDateTime(date, {8, 0});
        if (!context->shifts().current())
            QVERIFY(context->shifts().open(100'000, {cashier().id}).ok());
        clock->t = QDateTime(date, {15, 0});
        QVERIFY(sell(key, qty));
        clock->t = QDateTime(date, {20, 0});
        closeRegister(false);
    }
    void restoreFrom(const QString &backup)
    {
        QVERIFY(context->restore(backup).ok());
        context->scheduler().waitIdle();
        context->user = owner();
    }

    std::pair<QUrl, std::optional<Error>> sendTables(const QString &title, const QList<SheetTable> &tables)
    {
        QSignalSpy sent(&g(), &GoogleSheets::sent);
        g().send(title, tables);
        [&] { QTRY_COMPARE_WITH_TIMEOUT(sent.size(), 1, 20'000); }();
        return {sent[0][0].toUrl(), sent[0][1].value<std::optional<Error>>()};
    }
    QList<SheetTable> report(const DateRange &range) { return reportTables(context->reports(), range, context->settings().shop()); }

    qint64 sell(const char *key, Milli qty)
    {
        const auto cart = cartOf(context->catalog(), ids, {{key, qty}});
        const auto total = context->sales().price(cart).total;
        const auto sold = context->sales().finalize(cart, {PayMethod::Cash, total}, {total}, {cashier().id});
        if (!sold.ok())
            qFatal("Penjualan contoh gagal: %s", qPrintable(errorText(sold.error())));
        return sold.value().saleId;
    }
    void cancel(qint64 sale)
    {
        const auto done = context->sales().voidSale(sale, VoidReason::WrongItem, {}, PayMethod::Cash, {owner().id});
        QVERIFY(done.ok());
    }
    void closeRegister(bool openAgain = true)
    {
        const Actor rina{cashier().id};
        const auto shift = context->shifts().current();
        const auto counted = context->shifts().count(100'000, rina);
        const auto closed = context->shifts().close(100'000, counted.value().expected, {}, rina);
        QVERIFY(closed.ok());
        g().registerClosed(shift->id);
        if (openAgain)
            QVERIFY(context->shifts().open(100'000, rina).ok());
    }
    void settle()
    {
        QTRY_VERIFY_WITH_TIMEOUT(g().waiting().isEmpty() && !g().isUpdating(), 20'000);
    }
};

const DateRange kDay{{2026, 12, 23}, {2026, 12, 23}};

bool same(const FakeGoogle::Sheet &sheet, int row, int column, const Cell &cell)
{
    const auto got = sheet.value(row, column);
    const auto pattern = sheet.pattern(row, column);
    switch (cell.kind) {
    case Cell::Kind::Empty: return got.isUndefined() || got.isNull();
    case Cell::Kind::Text: return got.isString() && got.toString() == cell.text;
    case Cell::Kind::Count:
    case Cell::Kind::Money: return got.toInteger(-1) == cell.number && pattern == "NUMBER #,##0"_L1;
    case Cell::Kind::Quantity: return qRound64(got.toDouble(-1) * 1000) == cell.number && pattern == " "_L1;
    case Cell::Kind::Date: return QDate(1899, 12, 30).addDays(got.toInteger()) == cell.date() && pattern == "DATE dd/mm/yyyy"_L1;
    case Cell::Kind::Time: return qRound64(got.toDouble(-1) * 86'400) == cell.number && pattern == "TIME hh:mm"_L1;
    }
    return false;
}

// kosong = setiap sel sama dengan tabelnya, tanpa sisa baris
QString difference(const FakeGoogle::File &file, const QList<SheetTable> &tables)
{
    for (const auto &table : tables) {
        const auto *sheet = file.sheet(table.name);
        if (!sheet)
            return u"tidak ada lembar "_s + table.name;
        if (sheet->lastRow() != table.rows.size())
            return u"%1: %2 baris, seharusnya %3"_s.arg(table.name).arg(sheet->lastRow()).arg(table.rows.size());
        for (int c = 0; c < table.headers.size(); ++c) {
            if (sheet->text(0, c) != table.headers[c])
                return u"%1: judul kolom %2"_s.arg(table.name).arg(c);
            for (int r = 0; r < table.rows.size(); ++r) {
                if (!same(*sheet, r + 1, c, table.rows[r].value(c)))
                    return u"%1: baris %2 kolom %3 berisi %4"_s.arg(table.name).arg(r + 1).arg(c).arg(sheet->value(r + 1, c).toVariant().toString());
            }
        }
    }
    return {};
}

} // namespace

class TstGoogleSheets : public QObject
{
    Q_OBJECT
private slots:
    // setiap sel di Google harus sama dengan tabel laporannya
    void laporan_samaPersis()
    {
        GoogleShop s;
        s.sampleDay();
        const auto tables = s.report(kDay);
        const auto [link, error] = s.sendTables(u"Laporan 23 Desember 2026"_s, tables);
        QVERIFY(!error);
        QCOMPARE(link.toString(), u"https://docs.google.com/spreadsheets/d/"_s + s.files.firstKey());
        const auto &file = *s.only();
        QCOMPARE(file.title, u"Laporan 23 Desember 2026, Toko Berkah"_s);
        QCOMPARE(file.locale, u"id_ID"_s);
        QCOMPARE(file.sheets.size(), 5);
        QCOMPARE(tables.size(), 5);
        QCOMPARE(difference(file, tables), QString());
        for (int t = 0; t < 5; ++t) {
            const auto &sheet = file.sheets[t];
            QCOMPARE(sheet.title, tables[t].name);
            QCOMPARE(sheet.frozen, 1);
            for (int c = 0; c < tables[t].headers.size(); ++c) {
                QVERIFY(sheet.cells.value({0, c})["userEnteredFormat"_L1]["textFormat"_L1]["bold"_L1].toBool());
                QVERIFY(sheet.widths[c] >= 80 && sheet.widths[c] <= 360);
            }
        }
        QCOMPARE(file.sheet(u"Ringkasan"_s)->number(4, 1), 562'000);
        QCOMPARE(file.sheet(u"Ringkasan"_s)->number(5, 1), 61'950);
    }

    // teks yang mirip rumus tetap teks
    void teksMiripRumus_tetapTeks()
    {
        GoogleShop s;
        const SheetTable table{u"Coba"_s, {u"A"_s}, {{Cell::of(u"=HYPERLINK(\"http://x\")"_s)}, {Cell::of(u"0047"_s)}, {Cell::of(QString(60'000, u'x'))}, {Cell::of(u"Kopi \"A\" \\ é 🍜"_s)}}};
        const auto [link, error] = s.sendTables(u"Coba"_s, {table});
        QVERIFY(!error);
        const auto &sheet = s.only()->sheets[0];
        const auto first = sheet.cells.value({1, 0});
        QCOMPARE(first["userEnteredValue"_L1].toObject().keys(), QStringList(u"stringValue"_s));
        QCOMPARE(sheet.text(1, 0), u"=HYPERLINK(\"http://x\")"_s);
        QCOMPARE(sheet.text(2, 0), u"0047"_s);
        QCOMPARE(sheet.text(3, 0).size(), 40'000);
        QCOMPARE(sheet.text(4, 0), u"Kopi \"A\" \\ é 🍜"_s);
    }

    void laporanBesar_dibagiDanBerurutan()
    {
        GoogleShop s;
        SheetTable table{u"Daftar"_s, {u"No"_s, u"Barang"_s, u"Total"_s}, {}};
        for (int i = 0; i < 30'000; ++i)
            table.rows << QList<Cell>{Cell::count(i), Cell::of(u"Beras ramos, minyak goreng, telur ayam %1"_s.arg(i)), Cell::money(i * 500)};
        QSignalSpy sent(&s.g(), &GoogleSheets::sent);
        s.g().send(u"Besar"_s, {table});
        QTRY_VERIFY_WITH_TIMEOUT(s.count(u":batchUpdate"_s) == 2, 20'000);
        QVERIFY2(s.only()->title.startsWith(u"(belum lengkap) "_s), qPrintable(s.only()->title));
        QTRY_COMPARE_WITH_TIMEOUT(sent.size(), 1, 30'000);
        QVERIFY(!sent[0][1].value<std::optional<Error>>());
        QCOMPARE(s.only()->title, u"Besar, Toko Berkah"_s);
        QVERIFY(s.count(u":batchUpdate"_s) >= 3);
        QVERIFY2(s.biggestBody < 2'000'000, qPrintable(QString::number(s.biggestBody)));
        const auto &sheet = s.only()->sheets[0];
        QCOMPARE(sheet.lastRow(), 30'000);
        for (int i = 0; i < 30'000; i += 7)
            QCOMPARE(sheet.number(i + 1, 0), i);
    }

    // dicoba lagi: file yang sama. laporan lain: file sendiri
    void gagalDiTengah_ditandaiLaluDipakaiLagi()
    {
        GoogleShop s;
        s.sampleDay();
        s.troubles << FakeGoogle::Trouble{500, {}, 99, u":batchUpdate"_s};
        const auto [link, error] = s.sendTables(u"Laporan A"_s, s.report(kDay));
        QVERIFY(error && error->code == ErrorCode::GoogleBusy);
        QVERIFY(link.isEmpty());
        QCOMPARE(s.only()->title, u"(belum lengkap) Laporan A, Toko Berkah"_s);
        QVERIFY(s.sendTables(u"Laporan A"_s, s.report(kDay)).second);
        QCOMPARE(s.files.size(), 1);
        QVERIFY(s.sendTables(u"Laporan B"_s, s.report(kDay)).second);
        QCOMPARE(s.files.size(), 2);
        s.troubles.clear();
        QVERIFY(!s.sendTables(u"Laporan B"_s, s.report(kDay)).second);
        QCOMPARE(s.files.size(), 2);
        QVERIFY(!s.sendTables(u"Laporan B"_s, s.report(kDay)).second);
        QCOMPARE(s.files.size(), 3);
    }

    void jawabanTerakhirHilang_filenyaTidakDitimpaLaporanLain()
    {
        GoogleShop s;
        s.sampleDay();
        s.troubles << FakeGoogle::Trouble{.times = 2, .path = u":batchUpdate"_s, .applied = true};
        const auto [link, error] = s.sendTables(u"Laporan A"_s, s.report(kDay));
        QCOMPARE(error->code, ErrorCode::GoogleOffline);
        QCOMPARE(s.only()->title, u"Laporan A, Toko Berkah"_s);
        QVERIFY(!s.sendTables(u"Laporan B"_s, s.report({{2026, 12, 1}, {2026, 12, 2}})).second);
        QCOMPARE(s.files.size(), 2);
        for (const auto &file : s.files)
            QCOMPARE(file.sheet(u"Ringkasan"_s)->number(4, 1), file.title.startsWith(u"Laporan A"_s) ? 562'000 : 0);
    }

    // kiriman yang dibatalkan masih di jalan waktu laporan berikutnya dikirim
    void dibatalkan_tidakMenimpaLaporanBerikutnya_data()
    {
        QTest::addColumn<bool>("slow");
        QTest::newRow("Google sibuk") << false;
        QTest::newRow("internet lambat") << true;
    }

    void dibatalkan_tidakMenimpaLaporanBerikutnya()
    {
        QFETCH(bool, slow);
        GoogleShop s;
        s.g().setPace(100);
        s.sampleDay();
        auto big = s.report({{2026, 12, 1}, {2026, 12, 23}});
        while (big[4].rows.size() < 6000)
            big[4].rows << big[4].rows.first();
        if (!slow)
            s.troubles << FakeGoogle::Trouble{429, "{}", 2, u":batchUpdate"_s, 1};
        s.g().send(u"Laporan panjang"_s, big);
        QTRY_COMPARE_WITH_TIMEOUT(s.count(u":batchUpdate"_s), 1, 20'000);
        if (slow)
            s.delayMs = 700;
        QTRY_VERIFY_WITH_TIMEOUT(s.count(u":batchUpdate"_s) >= 2, 20'000);
        s.g().stopSending();
        s.delayMs = 0;
        QVERIFY(!s.sendTables(u"Laporan panjang"_s, s.report(kDay)).second);
        QTest::qWait(1200);
        for (const auto &file : s.files) {
            if (!file.title.startsWith(u"(belum lengkap)"_s))
                QCOMPARE(file.sheet(u"Daftar transaksi"_s)->lastRow(), 7);
        }
        QVERIFY(s.revenueIn("panjang") == 562'000);
    }

    // filenya sudah dibuat, tapi nomornya tidak pernah sampai
    void pembuatanFileJawabannyaHilang_tidakJadiDua()
    {
        GoogleShop s;
        s.troubles << FakeGoogle::Trouble{.path = u"/v4/spreadsheets"_s, .applied = true};
        QVERIFY(s.sendTables(u"Laporan Pak De's \\ A"_s, s.report(kDay)).second);
        QVERIFY(!s.sendTables(u"Laporan Pak De's \\ A"_s, s.report(kDay)).second);
        QCOMPARE(s.files.size(), 1);

        QVERIFY(s.g().setAutomatic(true).ok());
        s.troubles << FakeGoogle::Trouble{.path = u"/v4/spreadsheets"_s, .applied = true};
        s.sell("beras", 1000);
        s.closeRegister();
        s.settle();
        QCOMPARE(s.files.size(), 2);
        QCOMPARE(s.revenueIn("Desember"), 15'000);

        // file bulanannya dibuang, lalu jawaban penggantinya hilang juga
        for (auto &file : s.files)
            file.trashed = true;
        s.troubles << FakeGoogle::Trouble{.path = u"/v4/spreadsheets"_s, .applied = true};
        s.g().sendNow();
        s.settle();
        QCOMPARE(s.files.size(), 3);
        QCOMPARE(s.revenueIn("Desember"), 15'000);
    }

    void ditutupSelagiMembuatFile_tidakJadiDua()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.delayMs = 80;
        s.sell("beras", 1000);
        s.closeRegister();
        QTRY_COMPARE(s.count(u"/v4/spreadsheets"_s), 1);
        QTRY_COMPARE(s.files.size(), 1);
        s.reopenAll();
        s.delayMs = 0;
        s.g().onStart();
        s.settle();
        QCOMPARE(s.files.size(), 1);
        QCOMPARE(s.revenueIn("Desember"), 15'000);
    }

    void bahasaFileDitolak_tetapTerkirim()
    {
        GoogleShop s;
        s.localeRefused = true;
        QVERIFY(!s.sendTables(u"Laporan"_s, s.report(kDay)).second);
        QCOMPARE(s.only()->locale, QString());
    }

    void internetPutus_diberiTahu()
    {
        GoogleShop s;
        s.turnOff();
        const auto [link, error] = s.sendTables(u"Laporan"_s, s.report(kDay));
        QCOMPARE(error->code, ErrorCode::GoogleOffline);
        s.turnOn();
        QVERIFY(!s.sendTables(u"Laporan"_s, s.report(kDay)).second);
    }

    void dibatalkan_tidakMelapor()
    {
        GoogleShop s;
        s.delayMs = 30;
        QSignalSpy sent(&s.g(), &GoogleSheets::sent);
        s.g().send(u"Laporan"_s, s.report(kDay));
        QTRY_VERIFY(s.count(u"/v4/"_s) >= 1);
        s.g().stopSending();
        QVERIFY(!s.g().isSending());
        QTest::qWait(200);
        QCOMPARE(sent.size(), 0);
    }

    // --- bulanan ---

    void matiDariAwal()
    {
        GoogleShop s;
        QVERIFY(!s.g().automatic());
        s.sell("beras", 1000);
        s.closeRegister();
        QTest::qWait(80);
        QCOMPARE(s.requests.size(), 0);
        QVERIFY(s.g().waiting().isEmpty());
    }

    void tutupKasir_mengisiFileBulanItu()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.sell("beras", 1000);
        s.closeRegister();
        QCOMPARE(s.g().waiting(), QList<QDate>{QDate(2026, 12, 1)});
        s.settle();
        QCOMPARE(s.only()->title, u"Laporan Desember 2026, Toko Berkah"_s);
        const auto *days = s.only()->sheet(u"Omzet per hari"_s);
        QCOMPARE(days->lastRow(), 23);
        QCOMPARE(days->number(23, 2), 15'000);
        QCOMPARE(s.g().lastFile().toString(), u"https://docs.google.com/spreadsheets/d/"_s + s.files.firstKey());
        QCOMPARE(s.g().lastSent(), s.clock->t);

        s.clock->t = s.clock->t.addDays(1);
        s.sell("beras", 2000);
        s.closeRegister();
        s.settle();
        days = s.only()->sheet(u"Omzet per hari"_s);
        QCOMPARE(days->lastRow(), 24);
        QCOMPARE(days->number(23, 2), 15'000);
        QCOMPARE(days->number(24, 2), 30'000);
        QCOMPARE(s.only()->sheet(u"Daftar transaksi"_s)->lastRow(), 2);
    }

    // mengirim ulang mengganti isinya, bukan menambah
    void kirimUlang_tidakDobel_sisaBarisLamaHilang()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        const auto sale = s.sell("beras", 1000);
        s.sell("minyak", 1000);
        s.closeRegister();
        s.settle();
        QCOMPARE(s.only()->sheet(u"Barang terjual"_s)->lastRow(), 2);
        s.cancel(sale);
        s.closeRegister();
        s.settle();
        QCOMPARE(s.only()->sheet(u"Barang terjual"_s)->lastRow(), 1);
        QCOMPARE(s.only()->sheet(u"Daftar transaksi"_s)->lastRow(), 2);
        QCOMPARE(s.only()->sheet(u"Ringkasan"_s)->number(4, 1), 22'000);
        s.g().sendNow();
        s.settle();
        QCOMPARE(s.only()->sheet(u"Daftar transaksi"_s)->lastRow(), 2);
    }

    void pembatalanBulanLalu_ikutDibetulkan()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        const auto sale = s.sell("beras", 1000);
        s.clock->t = s.clock->t.addSecs(3600);
        s.closeRegister();
        s.settle();
        s.clock->t = QDateTime({2027, 1, 5}, {9, 0});
        s.sell("minyak", 1000);
        s.cancel(sale);
        s.closeRegister();
        s.settle();
        QCOMPARE(s.files.size(), 2);
        QHash<QString, double> revenue;
        for (const auto &file : s.files)
            revenue[file.title] = file.sheet(u"Ringkasan"_s)->number(4, 1);
        QCOMPARE(revenue.value(u"Laporan Desember 2026, Toko Berkah"_s, -1), 0);
        QCOMPARE(revenue.value(u"Laporan Januari 2027, Toko Berkah"_s, -1), 22'000);
        for (const auto &file : s.files) {
            if (file.title.contains(u"Desember"_s))
                QCOMPARE(file.sheet(u"Omzet per hari"_s)->lastRow(), 31);
        }
    }

    void lewatTengahMalamAkhirBulan_duaFile()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.clock->t = QDateTime({2026, 12, 31}, {22, 0});
        s.sell("beras", 1000);
        s.clock->t = QDateTime({2027, 1, 1}, {0, 20});
        s.sell("minyak", 1000);
        s.closeRegister();
        QCOMPARE(s.g().waiting().size(), 2);
        s.settle();
        QCOMPARE(s.files.size(), 2);
    }

    void internetPutus_menungguLaluTerkirim()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.disconnectInternet();
        s.sell("beras", 1000);
        s.closeRegister();
        QTRY_VERIFY_WITH_TIMEOUT(s.g().problem().has_value(), 15'000);
        QCOMPARE(s.g().problem()->code, ErrorCode::GoogleOffline);
        QCOMPARE(s.g().waiting().size(), 1);
        QVERIFY(!s.g().needsOwner());
        s.connectInternet();
        s.settle();
        QVERIFY(!s.g().problem());
        QCOMPARE(s.only()->sheet(u"Ringkasan"_s)->number(4, 1), 15'000);
    }

    void aplikasiDitutup_antreannyaTetapAda()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.disconnectInternet();
        s.sell("beras", 1000);
        s.closeRegister();
        s.connectInternet();
        s.reopenAll();
        QCOMPARE(s.g().waiting().size(), 1);
        QCOMPARE(s.files.size(), 0);
        s.g().onStart();
        s.settle();
        QCOMPARE(s.files.size(), 1);
    }

    // ada penjualan lagi selagi yang tadi masih dikirim
    void tutupLagiWaktuMengirim_dikirimUlang()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.delayMs = 40;
        s.sell("beras", 1000);
        s.closeRegister();
        QTRY_VERIFY(s.g().isUpdating());
        QTRY_VERIFY(s.count(u"/v4/"_s) >= 1);
        s.sell("minyak", 1000);
        s.closeRegister();
        s.settle();
        QCOMPARE(s.only()->sheet(u"Ringkasan"_s)->number(4, 1), 37'000);
    }

    void fileDihapus_dibuatLagi_data()
    {
        QTest::addColumn<bool>("trash");
        QTest::newRow("di tempat sampah") << true;
        QTest::newRow("hilang") << false;
    }

    void fileDihapus_dibuatLagi()
    {
        QFETCH(bool, trash);
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.sell("beras", 1000);
        s.closeRegister();
        s.settle();
        const auto old = s.files.firstKey();
        if (trash)
            s.files[old].trashed = true;
        else
            s.files.clear();
        s.sell("beras", 1000);
        s.closeRegister();
        s.settle();
        s.files.remove(old);
        QCOMPARE(s.only()->sheet(u"Ringkasan"_s)->number(4, 1), 30'000);
    }

    // catatan Pemilik di file itu tidak boleh hilang
    void milikPemilik_tidakTersentuh()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.sell("beras", 1000);
        s.closeRegister();
        s.settle();
        auto &file = *s.only();
        file.title = u"Laporan buat Bapak"_s;
        const QJsonObject note{{u"userEnteredValue"_s, QJsonObject{{u"stringValue"_s, u"catatan"_s}}}};
        FakeGoogle::Sheet own;
        own.id = 12;
        own.title = u"Belanja"_s;
        own.cells[{0, 0}] = note;
        file.sheets.prepend(own);
        for (auto &sheet : file.sheets) {
            if (sheet.title == u"Ringkasan"_s)
                sheet.cells[{3, 5}] = note;
            if (sheet.title == u"Omzet per hari"_s)
                sheet.title = u"Harian"_s;
        }
        file.sheets.removeIf([](const FakeGoogle::Sheet &sheet) { return sheet.title == u"Cara bayar"_s; });
        s.sell("beras", 1000);
        s.closeRegister();
        s.settle();
        const auto &after = *s.only();
        QCOMPARE(after.title, u"Laporan buat Bapak"_s);
        QCOMPARE(after.sheet(u"Belanja"_s)->text(0, 0), u"catatan"_s);
        QCOMPARE(after.sheet(u"Ringkasan"_s)->text(3, 5), u"catatan"_s);
        QVERIFY(after.sheet(u"Omzet per hari"_s) && after.sheet(u"Cara bayar"_s));
        QCOMPARE(after.sheets.size(), 6);
        QCOMPARE(after.sheet(u"Ringkasan"_s)->number(4, 1), 30'000);
    }

    // Pemilik punya lembar bernama sama
    void namaLembarBentrok_diberiAngka()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.sell("beras", 1000);
        s.closeRegister();
        s.settle();
        auto &file = *s.only();
        file.sheets.removeIf([](const FakeGoogle::Sheet &sheet) { return sheet.title == u"Cara bayar"_s; });
        FakeGoogle::Sheet own;
        own.id = 12;
        own.title = u"cara BAYAR"_s;
        file.sheets << own;
        s.g().sendNow();
        s.settle();
        QVERIFY(s.only()->sheet(u"Cara bayar 2"_s));
        QCOMPARE(s.only()->sheet(u"cara BAYAR"_s)->lastRow(), -1);
        s.g().sendNow();
        s.settle();
        QVERIFY(s.only()->sheet(u"Cara bayar 2"_s));
        QCOMPARE(s.only()->sheets.size(), 6);
    }

    // jawabannya hilang di jalan, padahal kirimannya sudah masuk
    void jawabanHilang_tidakMacet()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.sell("beras", 1000);
        s.closeRegister();
        s.settle();
        s.only()->sheets.removeIf([](const FakeGoogle::Sheet &sheet) { return sheet.title == u"Cara bayar"_s; });
        s.troubles << FakeGoogle::Trouble{400, R"({"error":{"code":400,"message":"already exists"}})", 1, u":batchUpdate"_s};
        s.g().sendNow();
        s.settle();
        QVERIFY(s.only()->sheet(u"Cara bayar"_s));
        QVERIFY(!s.g().problem());
    }

    void akunDiganti_fileBaru()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.sell("beras", 1000);
        s.closeRegister();
        s.settle();
        s.g().signOut();
        QVERIFY(!s.g().automatic());
        QVERIFY(!s.g().lastSent() && s.g().lastFile().isEmpty());
        s.account = u"anak@example.com"_s;
        QSignalSpy failed(&s.g(), &GoogleSheets::signInFailed);
        s.g().signIn();
        QTRY_VERIFY(s.g().isSignedIn());
        QTRY_COMPARE(s.g().email(), u"anak@example.com"_s);
        QVERIFY(s.g().setAutomatic(true).ok());
        s.g().sendNow();
        s.settle();
        QCOMPARE(s.files.size(), 2);
        QCOMPARE(failed.size(), 0);
    }

    void loginHabis_antreDanMintaPemilik()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.revokeEverything();
        s.sell("beras", 1000);
        s.closeRegister();
        QTRY_VERIFY(!s.g().isSignedIn());
        QCOMPARE(s.g().problem()->code, ErrorCode::GoogleExpired);
        QCOMPARE(s.g().needsOwner()->code, ErrorCode::GoogleExpired);
        QCOMPARE(s.g().waiting().size(), 1);
        QVERIFY(!QFile::exists(s.dir.filePath(u"google.dat"_s)));
        const auto asked = s.requests.size();
        QTest::qWait(150);
        QCOMPARE(s.requests.size(), asked);
        s.g().signIn();
        QTRY_VERIFY(s.g().isSignedIn());
        s.settle();
        QCOMPARE(s.files.size(), 1);
        QVERIFY(!s.g().needsOwner());
    }

    void masukLagiSelagiMenungguDicobaLagi_tidakMacet()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.g().setPace(1500);
        s.troubles << FakeGoogle::Trouble{429, "{}", 1, u"/v4/"_s};
        s.g().sendNow();
        QTRY_COMPARE(s.count(u"/v4/"_s), 1);
        s.revokeEverything();
        const auto [link, error] = s.sendTables(u"Laporan"_s, s.report(kDay));
        QCOMPARE(error->code, ErrorCode::GoogleExpired);
        QVERIFY(s.g().isUpdating());
        s.g().signIn();
        QTRY_VERIFY(s.g().isSignedIn());
        QTRY_VERIFY_WITH_TIMEOUT(s.g().waiting().isEmpty() && !s.g().isUpdating(), 5000);
        QCOMPARE(s.files.size(), 1);
    }

    // toko kedua dibuka dari cadangan toko pertama, akun Googlenya sama
    void tokoDariCadangan_filenyaSendiri()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.sell("beras", 1000);
        s.closeRegister();
        s.settle();
        const auto backup = s.context->backup().backupTo(s.dir.path());
        QVERIFY(backup.ok());

        UiShop other(UiShop::Fill::Nothing, false, s.config());
        other.clock->t = s.clock->t;
        QVERIFY(TokenStore(other.dir.filePath(u"google.dat"_s)).save({s.signedInAs(s.account), s.account, s.clock->t, s.config().clientId}).ok());
        QVERIFY(other.context->restore(backup.value()).ok());
        auto &google = other.context->google();
        google.setConfig(s.config());
        google.setPace(1);
        google.sendNow();
        QTRY_VERIFY_WITH_TIMEOUT(google.waiting().isEmpty() && !google.isUpdating(), 10'000);
        QCOMPARE(s.files.size(), 2);
        other.context->scheduler().waitIdle();

        // dipulihkan di toko yang sama, filenya tetap dipakai
        QVERIFY(s.context->restore(backup.value()).ok());
        s.g().sendNow();
        s.settle();
        QCOMPARE(s.files.size(), 2);
        s.context->scheduler().waitIdle();
    }

    // yang belum terkirim tetap diingat, juga pembetulan yang dibuat selagi mati
    void dimatikanLaluDinyalakan_tidakAdaYangTerlupa_data()
    {
        QTest::addColumn<bool>("signOut");
        QTest::newRow("dimatikan") << false;
        QTest::newRow("keluar dari Google") << true;
    }

    void dimatikanLaluDinyalakan_tidakAdaYangTerlupa()
    {
        QFETCH(bool, signOut);
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.clock->t = QDateTime({2026, 12, 28}, {12, 0});
        const auto wrong = s.sell("beras", 1000);
        s.day({2026, 12, 29}, "minyak", 1000);
        s.settle();
        s.day({2027, 1, 30}, "beras", 1000);
        s.settle();
        s.disconnectInternet();
        s.day({2027, 1, 31}, "beras", 2000);
        QTRY_VERIFY(s.g().problem().has_value());
        s.connectInternet();
        if (signOut)
            s.g().signOut();
        else
            QVERIFY(s.g().setAutomatic(false).ok());
        const auto before = s.requests.size();
        s.g().onStart();
        s.g().sendBeforeClosing();
        s.clock->t = QDateTime({2027, 2, 1}, {6, 0});
        s.cancel(wrong);
        s.clock->t = s.clock->t.addSecs(600);
        QTest::qWait(50);
        QVERIFY(s.requests.size() <= before + 1); // paling banyak satu, untuk mencabut izinnya
        if (signOut) {
            s.g().signIn();
            QTRY_VERIFY(s.g().isSignedIn());
        }
        QVERIFY(s.g().setAutomatic(true).ok());
        s.day({2027, 2, 1}, "mi", 1000);
        s.settle();
        QCOMPARE(s.revenueIn("Januari"), 45'000);
        QCOMPARE(s.revenueIn("Desember"), 22'000);
        QCOMPARE(s.files.size(), 3);
    }

    void dibatalkanSelagiMengirim_dikirimUlang()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.day({2026, 12, 28}, "beras", 1000);
        s.settle();
        QVERIFY(s.context->shifts().open(100'000, {s.cashier().id}).ok());
        const auto sale = s.sell("beras", 1000);
        s.delayMs = 40;
        const auto asked = s.count(u"/v4/"_s);
        s.closeRegister();
        QTRY_VERIFY(s.count(u"/v4/"_s) > asked);
        QVERIFY(s.g().isUpdating());
        QVERIFY(s.g().setAutomatic(false).ok());
        s.cancel(sale);
        QVERIFY(s.g().setAutomatic(true).ok());
        s.delayMs = 0;
        s.settle();
        QCOMPARE(s.revenueIn("Desember"), 15'000);
    }

    // jualan tanpa buka kasir, lalu pilihannya dimatikan sebentar
    void penjualanSebelumDimatikan_tidakTerlupa()
    {
        GoogleShop s;
        s.closeRegister(false);
        QVERIFY(s.g().setAutomatic(true).ok());
        s.clock->t = QDateTime({2026, 12, 31}, {15, 0});
        s.sell("beras", 1000);
        s.clock->t = QDateTime({2027, 1, 1}, {7, 0});
        QVERIFY(s.g().setAutomatic(false).ok());
        s.clock->t = QDateTime({2027, 1, 1}, {7, 30});
        QVERIFY(s.g().setAutomatic(true).ok());
        s.day({2027, 1, 1}, "mi", 1000);
        s.settle();
        QCOMPARE(s.revenueIn("Desember"), 15'000);
        QCOMPARE(s.revenueIn("Januari"), 3'500);
    }

    // yang belum pernah dikirim tidak ikut terkirim waktu dinyalakan
    void dinyalakan_tidakMengirimBulanLama()
    {
        GoogleShop s;
        s.day({2026, 10, 5}, "beras", 1000);
        s.day({2026, 11, 5}, "beras", 1000);
        s.clock->t = QDateTime({2026, 12, 5}, {8, 0});
        QVERIFY(s.g().setAutomatic(true).ok());
        s.day({2026, 12, 5}, "beras", 1000);
        s.settle();
        QCOMPARE(s.files.size(), 1);
    }

    void dipulihkanDiKomputerYangSama_filenyaDicocokkanLagi()
    {
        GoogleShop s;
        const auto early = s.context->backup().backupTo(s.dir.path());
        QVERIFY(early.ok());
        s.clock->t = s.clock->t.addSecs(3600);
        QVERIFY(s.g().setAutomatic(true).ok());
        s.day({2026, 12, 30}, "beras", 1000);
        s.settle();
        const auto backup = s.context->backup().backupTo(s.dir.path());
        QVERIFY(backup.ok());
        s.day({2026, 12, 31}, "beras", 2000);
        s.day({2027, 1, 1}, "beras", 3000);
        s.settle();
        QCOMPARE(s.revenueIn("Desember"), 45'000);
        s.restoreFrom(backup.value());
        QVERIFY(s.g().automatic());
        s.settle();
        QCOMPARE(s.revenueIn("Desember"), 15'000);
        QCOMPARE(s.revenueIn("Januari"), 0);
        s.day({2027, 1, 2}, "mi", 1000);
        s.settle();
        QCOMPARE(s.revenueIn("Januari"), 3'500);
        QCOMPARE(s.files.size(), 2);

        // cadangan dari sebelum pilihannya dinyalakan
        s.restoreFrom(early.value());
        QVERIFY(s.g().automatic());
        s.settle();
        QCOMPARE(s.revenueIn("Desember"), 0);
        QCOMPARE(s.files.size(), 2);
    }

    // datanya rusak, jadi waktu dibuka dipakai cadangan yang lebih lama
    void dataLamaWaktuDibuka_filenyaDicocokkanLagi()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.day({2026, 12, 30}, "beras", 1000);
        s.settle();
        const auto backup = s.context->backup().backupTo(s.dir.path());
        QVERIFY(backup.ok());
        s.day({2026, 12, 31}, "beras", 2000);
        s.settle();
        s.context.reset();
        for (const auto &end : {u""_s, u"-wal"_s, u"-shm"_s})
            QFile::remove(s.dir.filePath(u"KasirStok.db"_s + end));
        QVERIFY(QFile::copy(backup.value(), s.dir.filePath(u"KasirStok.db"_s)));
        s.reopenAll();
        s.g().onStart();
        s.settle();
        QCOMPARE(s.revenueIn("Desember"), 15'000);
        s.reopenAll();
        const auto asked = s.requests.size();
        s.g().onStart();
        QTest::qWait(60);
        QCOMPARE(s.requests.size(), asked);
    }

    void cadanganTokoLain_filenyaTidakTertimpa()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.day({2026, 12, 30}, "beras", 1000);
        s.settle();

        UiShop other(UiShop::Fill::Nothing, false);
        other.clock->t = QDateTime({2026, 12, 1}, {9, 0});
        QVERIFY(other.context->auth().createOwner(u"Pak Budi"_s, u"1234"_s).ok());
        other.context->user = other.owner();
        QVERIFY(other.context->settings().setShop({u"Toko Berkah"_s, {}, {}, {}}).ok());
        other.context->catalog().seedCategories(defaultCategories());
        other.ids = seedMockItems(other.context->catalog(), other.context->stock(), other.context->actor());
        const auto backup = other.context->backup().backupTo(other.dir.path());
        QVERIFY(backup.ok());

        s.restoreFrom(backup.value());
        QTest::qWait(60);
        QCOMPARE(s.revenueIn("Desember"), 15'000);
        QVERIFY(s.g().waiting().isEmpty());
        QVERIFY(s.g().setAutomatic(true).ok());
        s.g().sendNow();
        s.settle();
        QCOMPARE(s.files.size(), 2);
    }

    // bulan yang satu ditolak, bulan lain tetap terkirim
    void satuFileDikunci_bulanLainTetapTerkirim()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.clock->t = QDateTime({2026, 12, 20}, {9, 0});
        const auto sale = s.sell("beras", 1000);
        s.day({2026, 12, 31}, "minyak", 1000);
        s.settle();
        s.only()->locked = true;
        s.clock->t = QDateTime({2027, 1, 2}, {9, 0});
        s.cancel(sale);
        QSignalSpy told(&s.g(), &GoogleSheets::ownerNeeded);
        for (int day = 2; day < 5; ++day)
            s.day({2027, 1, day}, "mi", 1000);
        QTRY_COMPARE_WITH_TIMEOUT(s.g().waiting(), QList<QDate>{QDate(2026, 12, 1)}, 10'000);
        QTRY_VERIFY(!s.g().isUpdating());
        QCOMPARE(s.revenueIn("Januari"), 10'500);
        QCOMPARE(s.g().refused(), QList<QDate>{QDate(2026, 12, 1)});
        QCOMPARE(s.g().needsOwner()->code, ErrorCode::GoogleRefused);
        QCOMPARE(told.size(), 1);
        for (auto &file : s.files)
            file.locked = false;
        s.g().sendNow();
        s.settle();
        QCOMPARE(s.revenueIn("Desember"), 22'000);
        QVERIFY(s.g().refused().isEmpty() && !s.g().needsOwner());
    }

    // satu file bermasalah terus, padahal internetnya tadi juga sempat putus
    void satuFileBermasalah_bulanLainTetapTerkirim_data()
    {
        QTest::addColumn<int>("status");
        QTest::newRow("ditolak") << 403;
        QTest::newRow("gangguan server") << 500;
    }

    void satuFileBermasalah_bulanLainTetapTerkirim()
    {
        QFETCH(int, status);
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        const auto sale = s.sell("beras", 1000);
        s.day({2026, 12, 30}, "minyak", 1000);
        s.settle();
        s.troubles << FakeGoogle::Trouble{status, "{}", 9999, s.files.firstKey() + u":batchUpdate"_s};
        s.disconnectInternet();
        s.clock->t = QDateTime({2027, 1, 2}, {9, 0});
        s.cancel(sale);
        s.day({2027, 1, 2}, "mi", 1000);
        QTRY_VERIFY(s.g().problem().has_value());
        s.connectInternet();
        QTRY_COMPARE_WITH_TIMEOUT(s.g().waiting(), QList<QDate>{QDate(2026, 12, 1)}, 10'000);
        QCOMPARE(s.revenueIn("Januari"), 3'500);
        s.troubles.clear();
        s.settle();
        QCOMPARE(s.revenueIn("Desember"), 22'000);
    }

    void dipulihkanSetelahDimatikan_tetapMati()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.day({2026, 12, 30}, "beras", 1000);
        s.settle();
        const auto backup = s.context->backup().backupTo(s.dir.path());
        QVERIFY(backup.ok());
        QVERIFY(s.g().setAutomatic(false).ok());
        const auto asked = s.requests.size();
        s.restoreFrom(backup.value());
        QVERIFY(!s.g().automatic());
        QTest::qWait(60);
        QCOMPARE(s.requests.size(), asked);
    }

    // data toko yang kosong bukan pilihan Pemilik, jadi pilihan di cadangan yang dipakai
    void dipulihkanKeTokoKosong_pilihanCadanganDipakai()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        s.day({2026, 12, 30}, "beras", 1000);
        const auto backup = s.context->backup().backupTo(s.dir.path());
        QVERIFY(backup.ok());
        UiShop empty(UiShop::Fill::Nothing, false, s.config());
        QVERIFY(empty.context->restore(backup.value()).ok());
        empty.context->scheduler().waitIdle();
        QVERIFY(empty.context->google().automatic());
    }

    // kiriman yang terputus tidak boleh menghapus isi yang sudah ada
    void terputusDiTengah_isiLamaTidakHilang()
    {
        GoogleShop s;
        const auto big = [&](int rows) {
            auto tables = s.report(kDay);
            QList<Cell> one{Cell::day({2026, 12, 23}), Cell::time({8, 0}), Cell::of(u"0001"_s), Cell::of(u"Penjualan"_s), Cell::of(u"Beras ramos, minyak goreng"_s),
                            Cell::of(u"Tunai"_s), Cell(), Cell::of(u"Rina"_s), Cell::money(1000), Cell::money(1000), Cell()};
            tables[4].rows.clear();
            for (int i = 0; i < rows; ++i) {
                one[8].number = i;
                tables[4].rows << one;
            }
            return tables;
        };
        QNetworkAccessManager network;
        network.setProxy(QNetworkProxy::NoProxy);
        const auto config = s.config();
        GoogleClient client(config, network);
        client.setPace(1);
        client.setLogin(s.signedInAs(s.account));
        SheetWriter writer(config, client);
        QString id;
        std::optional<Result<QString>> done;
        const auto send = [&](int rows) {
            done.reset();
            writer.start({.file = id, .title = u"Bulan"_s, .tables = big(rows), .keepTitle = true}, {.created = [&](const QString &file) { id = file; }, .done = [&](const auto &r) { done = r; }});
            [&] { QTRY_VERIFY_WITH_TIMEOUT(done, 20'000); }();
        };
        send(6000);
        QVERIFY(done->ok());
        const auto *ledger = s.only()->sheet(u"Daftar transaksi"_s);
        QCOMPARE(ledger->lastRow(), 6000);
        s.troubles << FakeGoogle::Trouble{500, "{}", 99, u":batchUpdate"_s, 1};
        send(6100);
        QVERIFY(!done->ok());
        ledger = s.only()->sheet(u"Daftar transaksi"_s);
        QVERIFY(s.only()->title.startsWith(u"(belum lengkap)"_s));
        QCOMPARE(ledger->lastRow(), 6000);
        for (int r = 1; r <= 6000; r += 50)
            QCOMPARE(ledger->number(r, 8), r - 1);
        s.troubles.clear();
        send(4000);
        QVERIFY(done->ok());
        ledger = s.only()->sheet(u"Daftar transaksi"_s);
        QCOMPARE(ledger->lastRow(), 4000);
        QCOMPARE(ledger->pattern(4001, 8), u" "_s);
        QCOMPARE(s.only()->title, u"Bulan"_s);
    }

    // jualan, gangguan, dan aplikasi yang dibuka tutup dalam urutan acak. akhirnya semua file harus cocok
    void kejadianAcak_semuaFileCocok_data()
    {
        QTest::addColumn<int>("seed");
        for (int seed = 1; seed <= 8; ++seed)
            QTest::addRow("%d", seed) << seed;
    }

    void kejadianAcak_semuaFileCocok()
    {
        QFETCH(int, seed);
        QRandomGenerator random(seed);
        GoogleShop s;
        s.clock->t = QDateTime({2026, 11, 25}, {8, 0});
        QVERIFY(s.g().setAutomatic(true).ok());
        QList<qint64> sales;
        for (int step = 0; step < 70; ++step) {
            s.clock->t = s.clock->t.addSecs(random.bounded(3600, 24 * 3600));
            switch (random.bounded(12)) {
            case 0:
            case 1:
            case 2: sales << s.sell(random.bounded(2) ? "beras" : "minyak", 1000); break;
            case 3:
                if (!sales.isEmpty())
                    s.cancel(sales.takeAt(random.bounded(int(sales.size()))));
                break;
            case 4:
            case 5:
            case 6: s.closeRegister(); break;
            case 7: random.bounded(2) ? s.disconnectInternet() : s.connectInternet(); break;
            case 8: {
                const int status[] = {0, 429, 500, 503};
                s.troubles << FakeGoogle::Trouble{status[random.bounded(4)], "{}", random.bounded(1, 4), {}, random.bounded(3), random.bounded(2) == 1};
                break;
            }
            case 9:
                s.reopenAll();
                s.g().onStart();
                break;
            case 10:
                QVERIFY(s.g().setAutomatic(false).ok());
                QVERIFY(s.g().setAutomatic(true).ok());
                break;
            case 11:
                if (!s.files.isEmpty())
                    s.files[s.files.keys().at(random.bounded(int(s.files.size())))].trashed = true;
                break;
            }
            QTest::qWait(random.bounded(12));
        }
        s.connectInternet();
        s.troubles.clear();
        s.reopenAll();
        s.g().onStart();
        s.settle();
        for (const auto &file : std::as_const(s.files)) {
            if (file.trashed)
                continue;
            QVERIFY2(file.title.startsWith(u"Laporan "_s), qPrintable(file.title));
            const auto from = QDate(1899, 12, 30).addDays(file.sheet(u"Ringkasan"_s)->value(2, 1).toInteger());
            const auto to = QDate(1899, 12, 30).addDays(file.sheet(u"Ringkasan"_s)->value(3, 1).toInteger());
            const auto wrong = difference(file, s.report({from, to}));
            QVERIFY2(wrong.isEmpty(), qPrintable(file.title + u": "_s + wrong));
            const auto month = s.context->reports().summary({from, from.addMonths(1).addDays(-1)});
            QCOMPARE(file.sheet(u"Ringkasan"_s)->number(4, 1), double(month.revenue));
        }
        QStringList titles;
        for (const auto &file : s.files) {
            if (!file.trashed)
                titles << file.title;
        }
        QCOMPARE(titles.size(), QSet<QString>(titles.begin(), titles.end()).size());
    }

    void driveBelumDinyalakan_tetapJalan()
    {
        GoogleShop s;
        s.driveOff = true;
        QVERIFY(s.g().setAutomatic(true).ok());
        for (int i = 0; i < 2; ++i) {
            s.sell("beras", 1000);
            s.closeRegister();
            s.settle();
        }
        QCOMPARE(s.files.size(), 1);
    }

    void dataDipulihkan_kirimanBerhenti()
    {
        GoogleShop s;
        QVERIFY(s.g().setAutomatic(true).ok());
        const auto backup = s.context->backup().backupTo(s.dir.path());
        QVERIFY(backup.ok());
        s.delayMs = 50;
        s.sell("beras", 1000);
        s.closeRegister();
        QTRY_VERIFY(s.g().isUpdating());
        QVERIFY(s.context->restore(backup.value()).ok());
        QVERIFY(!s.g().isUpdating());
        const auto asked = s.requests.size();
        QTest::qWait(5);
        QVERIFY(s.requests.size() <= asked + 1);
        QVERIFY(s.g().isSignedIn());
        s.context->scheduler().waitIdle();
    }

    void kunciLain_dianggapBelumMasuk()
    {
        GoogleShop s;
        QVERIFY(s.g().isSignedIn());
        auto other = s.config();
        other.clientId = u"lain.apps.example"_s;
        s.g().setConfig(other);
        QVERIFY(!s.g().isSignedIn());
        s.g().setConfig({});
        QVERIFY(!s.g().isAvailable() && !s.g().isSignedIn());
        s.g().signIn();
        QVERIFY(!s.g().isSigningIn());
    }

    void tokenTidakMasukDatabaseAtauCadangan()
    {
        GoogleShop s(false);
        s.g().signIn();
        QTRY_COMPARE(s.g().email(), s.account);
        QVERIFY(s.g().setAutomatic(true).ok());
        s.sell("beras", 1000);
        s.closeRegister();
        s.settle();
        const auto backup = s.context->backup().backupTo(s.dir.path());
        QVERIFY(backup.ok());
        for (const auto &path : {backup.value(), s.dir.filePath(u"KasirStok.db"_s), s.dir.filePath(u"KasirStok.db-wal"_s), s.dir.filePath(u"google.dat"_s), s.dir.filePath(u"google.json"_s)}) {
            QFile file(path);
            QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(path));
            QVERIFY2(!file.readAll().contains("RAHASIA"), qPrintable(path));
        }
    }
};

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    TstGoogleSheets test;
    return runPart(&test, argc, argv);
}
#include "tst_google_sheets.moc"
