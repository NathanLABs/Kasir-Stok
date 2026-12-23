#include "core/costing.h"

#include <QTest>

using namespace ks;

class TstCosting : public QObject
{
    Q_OBJECT
private slots:
    void rataRata_setelahBeliLagi()
    {
        StockState s;
        putStock(s, 40000, 118000);
        QCOMPARE(averageCost(s), 2950);
        QCOMPARE(takeStock(s, 5000), 14750);
        QCOMPARE(s.qty, 35000);
        QCOMPARE(s.value, 103250);
        putStock(s, 40000, 124000);
        QCOMPARE(s.qty, 75000);
        QCOMPARE(s.value, 227250);
        QCOMPARE(averageCost(s), 3030);
    }

    void nilaiTidakPernahTersisa()
    {
        StockState s;
        putStock(s, 3000, 10000);
        QCOMPARE(takeStock(s, 1000), 3333);
        QCOMPARE(takeStock(s, 1000), 3334);
        QCOMPARE(takeStock(s, 1000), 3333);
        QCOMPARE(s.qty, 0);
        QCOMPARE(s.value, 0);
    }

    void pembatalanMengembalikanTepat()
    {
        StockState s;
        putStock(s, 3000, 10000);
        const StockState before = s;
        const Rupiah cost = takeStock(s, 2000);
        QVERIFY(s != before);
        putStock(s, 2000, cost);
        QCOMPARE(s.qty, before.qty);
        QCOMPARE(s.value, before.value);
    }

    void stokNol_memakaiModalTerakhir()
    {
        StockState s;
        QCOMPARE(s.hasCost, false);
        putStock(s, 10000, 6000);
        QCOMPARE(s.hasCost, true);
        takeStock(s, 10000);
        QCOMPARE(s.lastUnitCost, 600);
        QCOMPARE(averageCost(s), 600);
        QCOMPARE(valueOfIncrease(s, 20000), 12000);
    }

    void koreksiNaik_memakaiNilaiTepat()
    {
        StockState s;
        putStock(s, 3000, 10000); // rata-rata 3.333,33
        QCOMPARE(valueOfIncrease(s, 3000), 10000);
    }
};

QTEST_APPLESS_MAIN(TstCosting)
#include "tst_costing.moc"
