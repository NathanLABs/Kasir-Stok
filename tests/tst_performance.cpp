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
        {
            Transaction t(*shop.db);
            QVERIFY(Query(*shop.db,
                          u"WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 10000)"
                          " INSERT INTO items(id, name, name_key, category_id, kind, stock_qty, stock_value, has_cost, low_qty, created_at)"
                          " SELECT i, 'Barang ' || (i * 7919 % 10007) || ' rasa ' || (i % 97), 'barang ' || (i * 7919 % 10007) || ' rasa ' || (i % 97),"
                          " 1 + i % 5, 0, 1000000000, 1000000000, 1, 5000, 0 FROM n"_s).ok());
            QVERIFY(shop.exec(u"INSERT INTO item_units(item_id, name, factor, is_base, price, barcode)"
                              " SELECT id, 'pcs', 1000, 1, 1000 + id, CASE WHEN id % 10 > 0 THEN '899' || (1000000000 + id) END FROM items"_s));
            QVERIFY(Query(*shop.db,
                          u"WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 100000)"
                          " INSERT INTO sales(id, token, day, number, created_at, user_id, subtotal, discount, total)"
                          " SELECT i, 't' || i, date('2025-12-23', '+' || (i * 365 / 100000) || ' days'), i, i, ?, 3000, 0, 3000 FROM n"_s,
                          {shop.cashierId}).ok());
            QVERIFY(shop.exec(u"INSERT INTO sale_lines(sale_id, position, item_id, item_name, kind, unit_name, unit_factor, qty,"
                              " base_qty, unit_price, amount, discount_share, cost)"
                              " SELECT s.id, k.p, (s.id * 7 + k.p * 13) % 10000 + 1, 'Barang', 0, 'pcs', 1000, 1000, 1000, 1000, 1000, 0, 800"
                              " FROM sales s JOIN (SELECT 0 AS p UNION ALL SELECT 1 UNION ALL SELECT 2) k"_s));
            QVERIFY(shop.exec(u"INSERT INTO payments(sale_id, method, amount, tendered, change) SELECT id, id % 3, 3000, 3000, 0 FROM sales"_s));
            QVERIFY(Query(*shop.db,
                          u"INSERT INTO stock_moves(item_id, at, day, kind, qty, value, balance_qty, balance_value, sale_id, user_id)"
                          " SELECT l.item_id, s.created_at, s.day, 1, -1000, -800, 1000000000, 1000000000, s.id, ? FROM sale_lines l"
                          " JOIN sales s ON s.id = l.sale_id"_s,
                          {shop.cashierId}).ok());
            QVERIFY(t.commit());
        }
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
