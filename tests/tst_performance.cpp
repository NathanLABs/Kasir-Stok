// Kecepatan dengan 10.000 barang dan 100.000 transaksi.
#include "support.h"

#include <QElapsedTimer>
#include <QTest>

#include <algorithm>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

qint64 medianMs(const std::function<void(int)> &action, int times = 20)
{
    QList<qint64> spent;
    for (int i = 0; i < times; ++i) {
        QElapsedTimer timer;
        timer.start();
        action(i);
        spent << timer.nsecsElapsed();
    }
    std::sort(spent.begin(), spent.end());
    return (spent[times / 2] + 500'000) / 1'000'000;
}

} // namespace

class TstPerformance : public QObject
{
    Q_OBJECT
private slots:
    void tokoBesar_tetapCepat()
    {
        Shop shop;
        fillBigShop(*shop.db, shop.cashierId);
        QCOMPARE(shop.number(u"SELECT count(*) FROM sale_lines"_s), 300000);

        const auto open = medianMs([&](int) { shop.reopenDb(); }, 5);
        const auto scan = medianMs([&](int i) { QVERIFY(shop.catalog->findBarcode(u"899%1"_s.arg(1000000000 + i * 400 + 1))); });
        const auto item = medianMs([&](int i) { QVERIFY(shop.catalog->item(i * 400 + 1)); });
        const auto search = medianMs([&](int i) { QVERIFY(!shop.catalog->search(u"rasa %1"_s.arg(i + 10), {}, 16).isEmpty()); });
        const auto missing = medianMs([&](int) { QVERIFY(shop.catalog->search(u"tidak ada sama sekali"_s, {}).isEmpty()); });
        const auto frequent = medianMs([&](int) { QCOMPARE(shop.catalog->frequent().size(), 16); }, 5);
        const auto day = medianMs([&](int) { QVERIFY(shop.sales->list(u"2026-12-20"_s).size() > 200); });
        const auto history = medianMs([&](int) { QCOMPARE(shop.stock->history({}).size(), 200); });
        const auto low = medianMs([&](int) { QCOMPARE(shop.catalog->lowCount(), 0); });
        const auto sale = medianMs([&](int i) {
            Cart cart = Cart::fresh();
            for (int k = 0; k < 10; ++k)
                cart.lines << CartLine{i * 10 + k + 1, shop.catalog->item(i * 10 + k + 1)->base().id, 1000};
            const auto total = shop.sales->price(cart).total;
            const auto r = shop.sales->finalize(cart, {PayMethod::Cash, total}, {total}, shop.cashier());
            QVERIFY2(r.ok(), r.ok() ? "" : qPrintable(errorText(r.error()) + r.error().detail));
        });
        const DateRange year{{2025, 12, 23}, {2026, 12, 23}};
        const auto report = medianMs([&](int) {
            QVERIFY(shop.reports->summary(year).revenue > 280'000'000);
            QCOMPARE(shop.reports->points(year).size(), 13);
            QVERIFY(shop.reports->methods(year)[3] > 0);
            QCOMPARE(shop.reports->items(year, 10).size(), 10);
        }, 3);
        const auto week = medianMs([&](int) { QCOMPARE(shop.reports->points({{2026, 12, 1}, {2026, 12, 7}}).size(), 7); }, 5);
        const auto ledger = medianMs([&](int) { QVERIFY(shop.reports->ledger(year).size() >= 102'000); }, 3);
        const auto people = medianMs([&](int) { QCOMPARE(shop.customers->list().size(), 300); });
        const auto shiftId = shop.shifts->open(100'000, shop.cashier()).value();
        const auto count = medianMs([&](int) { QVERIFY(shop.shifts->count(100'000, shop.cashier()).ok()); });
        const auto back = medianMs([&](int i) {
            const auto line = shop.returns->lines(90'001 + i * 50).first().saleLineId;
            QVERIFY(shop.returns->save({90'001 + i * 50, {{line, 1000}}, ReturnReason::WrongItem}, shop.owner()).ok());
        });
        const auto totals = medianMs([&](int) { QVERIFY(shop.shifts->totals(shiftId).refunds > 0); });
        qInfo() << "ms: laporan setahun" << report << "seminggu" << week << "daftar transaksi setahun" << ledger << "pelanggan" << people
                << "hitung laci" << count << "rincian laci" << totals << "retur" << back;
        QVERIFY(report < 2000);
        QVERIFY(week < 200);
        QVERIFY(ledger < 1500);
        QVERIFY(people < 50);
        QVERIFY(count < 50);
        QVERIFY(totals < 50);
        QVERIFY(back < 300);
        qInfo() << "ms: buka" << open << "scan" << scan << "barang" << item << "cari" << search << "cari kosong" << missing
                << "sering dibeli" << frequent << "riwayat sehari" << day << "riwayat stok" << history << "menipis" << low
                << "jual 10 baris" << sale;
        QVERIFY(open < 1500);
        QVERIFY(scan + item < 20);
        QVERIFY(search < 80);
        QVERIFY(missing < 80);
        QVERIFY(frequent < 200);
        QVERIFY(day < 100);
        QVERIFY(history < 100);
        QVERIFY(low < 50);
        QVERIFY(sale < 300);
    }
};

QTEST_GUILESS_MAIN(TstPerformance)
#include "tst_performance.moc"
