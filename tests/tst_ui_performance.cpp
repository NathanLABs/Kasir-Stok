#include "app/ui/table.h"
#include "till.h"

#include <QCalendarWidget>
#include <QElapsedTimer>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

template <class Action>
qint64 slowestMs(int times, Action action)
{
    qint64 slowest = 0;
    for (int i = 0; i < times; ++i) {
        QElapsedTimer timer;
        timer.start();
        action(i);
        QCoreApplication::processEvents();
        slowest = qMax(slowest, timer.elapsed());
    }
    return slowest;
}

} // namespace

class TstUiPerformance : public QObject
{
    Q_OBJECT
private slots:
    void tokoBesar_layarnyaTetapCepat()
    {
        UiShop shop(UiShop::Fill::People, false);
        fillBigShop(shop.context->db(), shop.cashier().id);
        shop.clock->t = QDateTime({2026, 12, 20}, {10, 0});
        auto &shifts = shop.context->shifts();
        if (const auto old = shifts.current())
            QVERIFY(shifts.close(old->expected, old->expected, {}, {shop.owner().id}).ok());
        QVERIFY(shifts.open(0, {shop.owner().id}).ok());
        shop.context->user.reset();

        QElapsedTimer opening;
        opening.start();
        MainWindow window(*shop.context);
        window.resize(1366, 688);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.enter(shop.owner());
        QCoreApplication::processEvents();
        const auto open = opening.elapsed();

        qint64 now = 1000;
        const auto type = [&](const QString &text) {
            for (const QChar c : text) {
                QKeyEvent key(QEvent::KeyPress, c.unicode(), Qt::NoModifier, QString(c));
                key.setTimestamp(quint64(now += 4));
                QCoreApplication::sendEvent(window.windowHandle(), &key);
            }
        };
        auto *cashier = window.findChild<CashierScreen *>();
        const auto scan = slowestMs(20, [&](int i) {
            now += 500;
            type(u"899%1"_s.arg(1'000'000'000 + i * 400 + 1));
            QKeyEvent enter(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, u"\r"_s);
            enter.setTimestamp(quint64(now += 4));
            QCoreApplication::sendEvent(window.windowHandle(), &enter);
        });
        QCOMPARE(cashier->cart().lines.size(), 20);
        auto *search = find<QLineEdit>(&window, u"cashier.search"_s);
        const auto letter = slowestMs(8, [&](int i) { search->setText(u"rasa 12"_s.left(i + 1)); });
        search->clear();
        const auto pay = slowestMs(1, [&](int) {
            QTest::keyClick(search, Qt::Key_F12);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        });
        QCOMPARE(find<QLabel>(&window, u"done.change"_s)->text(), u"Rp0"_s);
        const auto items = slowestMs(3, [&](int) { window.go(Page::Items); });
        QCOMPARE(find<DataTable>(&window, u"items.table"_s)->rowCount(), 10'000);
        const auto history = slowestMs(3, [&](int) { window.go(Page::History); });
        const auto stock = slowestMs(3, [&](int) { window.go(Page::Stock); });
        const auto reports = slowestMs(3, [&](int) { window.go(Page::Reports); });
        const auto month = slowestMs(3, [&](int) { find<Button>(&window, u"report.month30"_s)->click(); });
        const auto year = slowestMs(1, [&](int) {
            whenDialog([](Dialog *dialog) {
                find<QCalendarWidget>(dialog, u"date.from"_s)->setSelectedDate({2026, 1, 1});
                find<Button>(dialog, u"date.show"_s)->click();
            });
            find<Button>(&window, u"report.pick"_s)->click();
        });
        const auto shift = slowestMs(3, [&](int) { window.go(Page::Shift); });
        const auto debts = slowestMs(3, [&](int) { window.go(Page::Debts); });
        const auto back = slowestMs(3, [&](int) { window.go(Page::Cashier); });
        qInfo() << "ms paling lama: buka" << open << "scan" << scan << "satu huruf" << letter << "bayar" << pay << "layar Barang" << items << "Riwayat"
                << history << "Stok" << stock << "Laporan" << reports << "30 hari" << month << "setahun" << year << "Tutup kasir" << shift << "Kasbon" << debts << "Kasir"
                << back;
        QVERIFY(open < 1500);
        QVERIFY(scan < 100);
        QVERIFY(letter < 150);
        QVERIFY(pay < 300);
        QVERIFY(items < 1000);
        QVERIFY(history < 500);
        QVERIFY(stock < 500);
        QVERIFY(reports < 500);
        QVERIFY(month < 500);
        QVERIFY(year < 2000);
        QVERIFY(shift < 500);
        QVERIFY(debts < 500);
        QVERIFY(back < 500);
    }
};

KS_UI_TEST_MAIN(TstUiPerformance)
#include "tst_ui_performance.moc"
