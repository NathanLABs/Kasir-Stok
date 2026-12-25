#include "app/backupscheduler.h"
#include "app/export/exportbutton.h"
#include "app/ui/table.h"
#include "core/zipfile.h"
#include "till.h"

#include <QComboBox>
#include <QRegularExpression>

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
        QTest::qWait(650);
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

        day.at(9, 10);
        day.pick("gas", 1);
        day.pick("galon", 2);
        day.expectTotal(u"Rp34.000"_s);
        day.payBy(Qt::Key_2);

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

        day.at(11, 0);
        day.pickWeighed("beras", u"10"_s);
        day.scanTimes("minyak", 2);
        day.expectTotal(u"Rp194.000"_s);
        day.payBy(Qt::Key_3);

        day.at(13, 0);
        day.window.enter(day.shop.owner());
        day.window.go(Page::Stock);
        day.scan(day.barcode("mi", 1));
        typeInto(day.get<QtyEdit>("stock.qty"), u"2"_s);
        typeInto(day.get<MoneyEdit>("stock.cost"), u"236000"_s);
        clickOn(day.get<Button>("stock.save"));

        day.at(14, 30);
        day.window.enter(day.shop.cashier());
        day.scan(day.barcode("mi", 1));
        day.expectTotal(u"Rp128.000"_s);
        day.payCash(u"130000"_s, u"Rp2.000"_s);

        day.at(15, 10);
        day.pickWeighed("beras", u"5"_s);
        day.scan(day.barcode("minyak"));
        day.expectTotal(u"Rp97.000"_s);
        day.shortcut(Qt::Key_F12);
        whenDialog([](Dialog *dialog) {
            typeInto(find<QLineEdit>(dialog, u"customer.search"_s), u"Bu Ani"_s);
            whenDialog([](Dialog *editor) { clickOn(find<Button>(editor, u"customer.save"_s)); });
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        });
        day.shortcut(Qt::Key_4, Qt::ControlModifier);
        typeInto(day.get<MoneyEdit>("pay.down"), u"37000"_s);
        clickOn(day.get<Button>("pay.finish"));
        QVERIFY(day.says(u"60.000"_s));
        day.next();

        day.at(16, 0);
        day.window.go(Page::Debts);
        whenDialog([](Dialog *dialog) {
            typeInto(find<MoneyEdit>(dialog, u"installment.amount"_s), u"25000"_s);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        });
        clickOn(day.get<Button>("debts.pay"));
        QCOMPARE(day.get<QLabel>("debts.balance")->text(), u"Rp35.000"_s);

        day.at(16, 30);
        day.window.go(Page::Shift);
        whenDialog([](Dialog *dialog) {
            typeInto(find<MoneyEdit>(dialog, u"cash.amount"_s), u"20000"_s);
            typeInto(find<QLineEdit>(dialog, u"cash.note"_s), u"Beli es batu"_s);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        });
        clickOn(day.get<Button>("shift.addCash"));

        day.at(17, 0);
        day.window.go(Page::History);
        auto *history = day.get<DataTable>("history.table");
        QCOMPARE(history->textAt(1, 1), u"0005"_s);
        QTest::mouseClick(history->viewport(), Qt::LeftButton, {}, history->visualRect(history->model()->index(1, 1)).center());
        whenDialog([](Dialog *dialog) {
            typeInto(find<QtyEdit>(dialog, u"return.line0"_s), u"5"_s);
            find<QComboBox>(dialog, u"return.reason"_s)->setCurrentIndex(1);
            typeInto(find<PinEdit>(dialog, u"return.pin"_s), u"1234"_s);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        });
        clickOn(day.get<Button>("history.return"));
        QCOMPARE(history->textAt(1, 5), u"Retur 16.000"_s);

        day.at(17, 30);
        day.window.go(Page::Shift);
        typeInto(day.get<MoneyEdit>("shift.counted"), u"478000"_s);
        QTest::keyClick(day.get<MoneyEdit>("shift.counted"), Qt::Key_Return);
        QCOMPARE(day.get<QLabel>("shift.expected")->text(), u"479.000"_s);
        QCOMPARE(day.get<QLabel>("shift.difference")->text(), u"1.000"_s);
        clickOn(day.get<Button>("shift.close"));
        QTRY_COMPARE(day.shop.slips.size(), 1);

        auto &context = *day.shop.context;
        const DateRange today{{2026, 12, 23}, {2026, 12, 23}};
        const auto sales = context.sales().list(u"2026-12-23"_s);
        QCOMPARE(sales.size(), 6);
        const std::pair<const char *, Milli> left[] = {{"mi", 136'000},   {"telur", 12'000}, {"beras", 31'000}, {"minyak", 14'000},
                                                       {"gula", 19'000},  {"kopi", 13'000},  {"teh", 29'000},   {"gas", 6000},
                                                       {"galon", 7000},   {"deterjen", 9000}, {"sabun", 22'000}};
        for (const auto &[key, qty] : left)
            QVERIFY2(day.shop.item(key).stockQty == qty, qPrintable(QString::fromLatin1(key) + u' ' + formatQty(day.shop.item(key).stockQty)));
        QTRY_COMPARE(day.shop.printed.size(), 6);
        for (const auto &receipt : day.shop.printed)
            QVERIFY(!receipt.copy);

        day.window.enter(day.shop.owner());
        day.window.go(Page::History);
        QVERIFY(day.says(u"5 transaksi, omzet Rp562.000, 1 batal, retur Rp16.000"_s));

        day.window.go(Page::Reports);
        clickOn(day.get<Button>("report.today"));
        QCOMPARE(day.get<QLabel>("report.revenue")->text(), u"Rp562.000"_s);
        QCOMPARE(day.get<QLabel>("report.profit")->text(), u"Rp61.950"_s);
        QCOMPARE(context.reports().methods(today), (std::array<Rupiah, 4>{274'000, 34'000, 194'000, 60'000}));
        QTemporaryDir folder;
        const auto path = folder.filePath(u"laporan.xlsx"_s);
        day.get<ExportButton>("report.export")->setPathChooser([path](const QString &, const QString &) { return path; });
        whenDialog([](Dialog *dialog) { clickOn(find<QPushButton>(dialog, u"export.xlsx"_s)); });
        clickOn(day.get<Button>("report.export"));
        QTRY_VERIFY(!context.exporter().busy());
        QFile exported(path);
        QVERIFY(exported.open(QIODevice::ReadOnly));
        const ZipReader zip(exported.readAll());
        const auto ledger = QString::fromUtf8(*zip.read(u"xl/worksheets/sheet5.xml"_s));
        static const QRegularExpression revenue(u"<c r=\"J\\d+\" s=\"2\"><v>(-?\\d+)</v>"_s);
        Rupiah sum = 0;
        int rows = 0;
        for (auto it = revenue.globalMatch(ledger); it.hasNext(); ++rows)
            sum += it.next().captured(1).toLongLong();
        QCOMPARE(rows, 7);
        QCOMPARE(sum, 562'000);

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
        QCOMPARE(other->reports().summary(today).revenue, 562'000);
        QCOMPARE(other->reports().summary(today).profit, 61'950);
        QCOMPARE(other->customers().list(u"Ani"_s).value(0).debt, 35'000);
        const auto shift = other->shifts().closed(1).value(0);
        QCOMPARE(shift.expected, 479'000);
        QCOMPARE(shift.counted, 478'000);
        QVERIFY(other->auth().verifyOwner(u"1234"_s).ok());
        QCOMPARE(other->settings().shop().name, u"Toko Berkah"_s);
    }
};

KS_UI_TEST_MAIN(TstDay)
#include "tst_day.moc"
