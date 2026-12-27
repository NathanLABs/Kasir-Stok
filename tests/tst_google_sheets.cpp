#include "app/backupscheduler.h"
#include "app/google/googlesheets.h"
#include "core/reporttables.h"
#include "fakegoogle.h"
#include "uisupport.h"

#include <QFile>
#include <QSignalSpy>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

struct GoogleShop : FakeGoogle, UiShop
{
    explicit GoogleShop(bool signedIn = true)
    {
        google = config();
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
    QString raw(const char *key) { return context->settings().raw(QString::fromLatin1(key)); }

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
    void closeRegister()
    {
        const Actor rina{cashier().id};
        const auto shift = context->shifts().current();
        const auto counted = context->shifts().count(100'000, rina);
        const auto closed = context->shifts().close(100'000, counted.value().expected, {}, rina);
        QVERIFY(closed.ok());
        g().registerClosed(shift->id);
        QVERIFY(context->shifts().open(100'000, rina).ok());
    }
    void settle()
    {
        QTRY_VERIFY_WITH_TIMEOUT(g().waiting().isEmpty() && !g().isUpdating(), 20'000);
    }
};

const DateRange kDay{{2026, 12, 23}, {2026, 12, 23}};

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
        int cells = 0;
        for (int t = 0; t < 5; ++t) {
            const auto &sheet = file.sheets[t];
            const auto &table = tables[t];
            QCOMPARE(sheet.title, table.name);
            QCOMPARE(sheet.frozen, 1);
            QCOMPARE(sheet.lastRow(), int(table.rows.size()));
            for (int c = 0; c < table.headers.size(); ++c) {
                QCOMPARE(sheet.text(0, c), table.headers[c]);
                const auto header = sheet.cells.value({0, c});
                QVERIFY(header["userEnteredFormat"_L1]["textFormat"_L1]["bold"_L1].toBool());
                QVERIFY(sheet.widths[c] >= 80 && sheet.widths[c] <= 360);
                for (int r = 0; r < table.rows.size(); ++r) {
                    const auto &cell = table.rows[r][c];
                    const auto got = sheet.value(r + 1, c);
                    ++cells;
                    switch (cell.kind) {
                    case Cell::Kind::Empty: QVERIFY(got.isUndefined() || got.isNull()); break;
                    case Cell::Kind::Text: QCOMPARE(got.toString(), cell.text); break;
                    case Cell::Kind::Count:
                    case Cell::Kind::Money:
                        QCOMPARE(got.toInteger(), cell.number);
                        QCOMPARE(sheet.pattern(r + 1, c), u"NUMBER #,##0"_s);
                        break;
                    case Cell::Kind::Quantity: QCOMPARE(qRound64(got.toDouble() * 1000), cell.number); break;
                    case Cell::Kind::Date:
                        QCOMPARE(QDate(1899, 12, 30).addDays(got.toInteger()), cell.date());
                        QCOMPARE(sheet.pattern(r + 1, c), u"DATE dd/mm/yyyy"_s);
                        break;
                    case Cell::Kind::Time:
                        QCOMPARE(qRound64(got.toDouble() * 86'400), cell.number);
                        QCOMPARE(sheet.pattern(r + 1, c), u"TIME hh:mm"_s);
                        break;
                    }
                }
            }
        }
        QVERIFY(cells > 80);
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

    // kiriman berikutnya memakai file yang tadi gagal, jadi tidak menumpuk
    void gagalDiTengah_ditandaiLaluDipakaiLagi()
    {
        GoogleShop s;
        s.sampleDay();
        s.troubles << FakeGoogle::Trouble{500, {}, 99, u":batchUpdate"_s};
        const auto [link, error] = s.sendTables(u"Laporan A"_s, s.report(kDay));
        QVERIFY(error && error->code == ErrorCode::GoogleBusy);
        QVERIFY(link.isEmpty());
        QCOMPARE(s.only()->title, u"(belum lengkap) Laporan A, Toko Berkah"_s);
        s.troubles.clear();
        QVERIFY(!s.sendTables(u"Laporan B"_s, s.report(kDay)).second);
        QCOMPARE(s.only()->title, u"Laporan B, Toko Berkah"_s);
        QVERIFY(!s.sendTables(u"Laporan C"_s, s.report(kDay)).second);
        QCOMPARE(s.files.size(), 2);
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
        QVERIFY(s.g().waiting().isEmpty());
        QTest::qWait(200);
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
        for (const auto &path : {backup.value(), s.dir.filePath(u"KasirStok.db"_s), s.dir.filePath(u"KasirStok.db-wal"_s), s.dir.filePath(u"google.dat"_s)}) {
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
