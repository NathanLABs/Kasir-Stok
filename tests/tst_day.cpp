// Satu hari jualan lewat layar, dari pembeli pertama sampai cadangannya dipulihkan di komputer lain.
#include "app/backupscheduler.h"
#include "app/ui/table.h"
#include "till.h"

#include <QComboBox>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

struct Day : Till
{
    void at(int hour, int minute) { shop.clock->t = QDateTime({2026, 12, 23}, {hour, minute}); }
    void scanTimes(const char *key, int times)
    {
        for (int i = 0; i < times; ++i)
            scan(barcode(key));
    }
    // Barang tanpa barcode: klik di rak lewat pencarian, lalu isi beratnya kalau ditimbang.
    void pickWeighed(const char *key, const QString &weight)
    {
        whenDialog([weight](Dialog *dialog) {
            typeInto(find<QtyEdit>(dialog, u"qty.value"_s), weight);
            QTest::keyClick(find<QtyEdit>(dialog, u"qty.value"_s), Qt::Key_Return);
        });
        typeInto(search, shop.item(key).name);
        shortcut(Qt::Key_Return);
    }
    void pick(const char *key, int times)
    {
        for (int i = 0; i < times; ++i) {
            typeInto(search, shop.item(key).name);
            shortcut(Qt::Key_Return);
        }
    }
    void expectTotal(const QString &total) { QCOMPARE(get<QLabel>("cart.total")->text(), total); }
    void payCash(const QString &received, const QString &change)
    {
        shortcut(Qt::Key_F12);
        human(received);
        shortcut(Qt::Key_Return);
        QCOMPARE(get<QLabel>("done.change")->text(), change);
        next();
    }
    void payBy(Qt::Key key)
    {
        shortcut(Qt::Key_F12);
        shortcut(key, Qt::ControlModifier);
        shortcut(Qt::Key_Return);
        next();
    }
    void next()
    {
        QTest::qWait(650); // kembaliannya sempat dibaca
        shortcut(Qt::Key_Return);
        QVERIFY(get<Button>("cart.pay")->isVisible());
        QVERIFY(lines().isEmpty());
    }
    bool says(const QString &text) { return visibleTexts(&window).join(u'\n').contains(text); }
};

} // namespace

class TstDay : public QObject
{
    Q_OBJECT
private slots:
    void satuHariJualan()
    {
        Day day;
        QVERIFY(day.shop.context->settings().setReceipt({u"POS-58"_s, 58, true}).ok());

        // 1. Belanja campuran dengan diskon, dibayar tunai.
        day.at(8, 5);
        day.scanTimes("mi", 5);
        day.pickWeighed("telur", u"0,5"_s);
        day.pickWeighed("beras", u"2"_s);
        day.scan(day.barcode("minyak"));
        day.pickWeighed("gula", u"1"_s);
        day.scan(day.barcode("kopi"));
        day.scanTimes("teh", 2);
        whenDialog([](Dialog *dialog) {
            typeInto(find<MoneyEdit>(dialog, u"disc.value"_s), u"2000"_s);
            QTest::keyClick(find<MoneyEdit>(dialog, u"disc.value"_s), Qt::Key_Return);
        });
        day.shortcut(Qt::Key_F4);
        day.expectTotal(u"Rp125.000"_s);
        day.payCash(u"150000"_s, u"Rp25.000"_s);

        // 2. QRIS.
        day.at(9, 10);
        day.pick("gas", 1);
        day.pick("galon", 2);
        day.expectTotal(u"Rp34.000"_s);
        day.payBy(Qt::Key_2);

        // 3. Salah barang: dibatalkan dengan PIN Pemilik.
        day.at(10, 20);
        day.scan(day.barcode("deterjen"));
        day.scanTimes("sabun", 3);
        day.expectTotal(u"Rp34.500"_s);
        day.payCash(u"50000"_s, u"Rp15.500"_s);
        day.window.go(Page::History);
        whenDialog([](Dialog *dialog) {
            typeInto(find<PinEdit>(dialog, u"void.pin"_s), u"1234"_s);
            clickOn(find<Button>(dialog, u"void.confirm"_s));
        });
        clickOn(day.get<Button>("history.void"));
        QVERIFY(day.says(u"Alasan: Salah barang. Stok sudah kembali."_s));
        day.window.go(Page::Cashier);

        // 4. Transfer.
        day.at(11, 0);
        day.pickWeighed("beras", u"10"_s);
        day.scanTimes("minyak", 2);
        day.expectTotal(u"Rp194.000"_s);
        day.payBy(Qt::Key_3);

        // 5. Barang datang: Pemilik mencatat dua dus.
        day.at(13, 0);
        day.window.enter(day.shop.owner());
        day.window.go(Page::Stock);
        day.scan(day.barcode("mi", 1));
        typeInto(day.get<QtyEdit>("stock.qty"), u"2"_s);
        typeInto(day.get<MoneyEdit>("stock.cost"), u"236000"_s);
        clickOn(day.get<Button>("stock.save"));

        // 6. Satu dus sekaligus, kembali ke Rina.
        day.at(14, 30);
        day.window.enter(day.shop.cashier());
        day.scan(day.barcode("mi", 1));
        day.expectTotal(u"Rp128.000"_s);
        day.payCash(u"130000"_s, u"Rp2.000"_s);

        // Hitungan hari itu.
        auto &context = *day.shop.context;
        const auto sales = context.sales().list(u"2026-12-23"_s);
        QCOMPARE(sales.size(), 5);
        QHash<PayMethod, Rupiah> byMethod;
        int voided = 0;
        for (const auto &sale : sales) {
            voided += sale.voided;
            if (!sale.voided)
                byMethod[sale.method] += sale.total;
        }
        QCOMPARE(voided, 1);
        QCOMPARE(byMethod[PayMethod::Cash], 253'000);
        QCOMPARE(byMethod[PayMethod::Qris], 34'000);
        QCOMPARE(byMethod[PayMethod::Transfer], 194'000);
        QCOMPARE(context.reports().summary({{2026, 12, 23}, {2026, 12, 23}}).revenue, 481'000);
        const std::pair<const char *, Milli> left[] = {{"mi", 131'000},   {"telur", 12'000}, {"beras", 36'000}, {"minyak", 15'000},
                                                       {"gula", 19'000},  {"kopi", 13'000},  {"teh", 29'000},   {"gas", 6000},
                                                       {"galon", 7000},   {"deterjen", 9000}, {"sabun", 22'000}};
        for (const auto &[key, qty] : left)
            QVERIFY2(day.shop.item(key).stockQty == qty, qPrintable(QString::fromLatin1(key) + u' ' + formatQty(day.shop.item(key).stockQty)));
        QTRY_COMPARE(day.shop.printed.size(), 5); // satu struk untuk setiap penjualan
        for (const auto &receipt : day.shop.printed)
            QVERIFY(!receipt.copy);

        // Pemilik melihat ringkasannya di Riwayat.
        day.window.enter(day.shop.owner());
        day.window.go(Page::History);
        QVERIFY(day.says(u"4 transaksi, omzet Rp481.000, 1 batal"_s));
        QCOMPARE(day.get<DataTable>("history.table")->rowCount(), 5);

        // Cadangannya dipulihkan di komputer lain: semuanya sama.
        context.scheduler().run();
        context.scheduler().waitIdle();
        QVERIFY(!context.scheduler().problem());
        const auto backup = context.backup().daily().first().path;
        QTemporaryDir elsewhere;
        auto opened = AppContext::open(elsewhere.path(), std::make_unique<FixedClock>(), 1000);
        QVERIFY(opened.ok());
        const auto other = opened.take();
        QVERIFY(other->restore(backup).ok());
        const auto copied = other->sales().list(u"2026-12-23"_s);
        QCOMPARE(copied.size(), sales.size());
        for (int i = 0; i < sales.size(); ++i) {
            QCOMPARE(copied[i].total, sales[i].total);
            QCOMPARE(copied[i].voided, sales[i].voided);
            QCOMPARE(copied[i].items, sales[i].items);
        }
        for (const auto &item : context.catalog().list(ItemFilter::All, {})) {
            const auto same = other->catalog().item(item.id);
            QVERIFY(same.has_value());
            QCOMPARE(same->stockQty, item.stockQty);
            QCOMPARE(same->averageCost, item.averageCost);
            QCOMPARE(same->base().price, item.base().price);
        }
        QVERIFY(other->auth().verifyOwner(u"1234"_s).ok());
        QCOMPARE(other->settings().shop().name, u"Toko Berkah"_s);
    }
};

KS_UI_TEST_MAIN(TstDay)
#include "tst_day.moc"
