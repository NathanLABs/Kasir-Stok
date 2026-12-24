#include "core/pricing.h"

#include <QTest>

using namespace ks;

class TstPricing : public QObject
{
    Q_OBJECT
private slots:
    void lineTotal_nilai()
    {
        QCOMPARE(lineTotal(30000, 500, 100), 15000);
        QCOMPARE(lineTotal(28500, 370, 100), 10500);  // 10.545
        QCOMPARE(lineTotal(18500, 1250, 100), 23100); // 23.125
        QCOMPARE(lineTotal(18500, 1250, 0), 23125);
        QCOMPARE(lineTotal(21099, 500, 100), 10500); // 10.549,5: tidak boleh dibulatkan dua kali
        QCOMPARE(lineTotal(3500, 5000, 0), 17500);
        QCOMPARE(lineTotal(15000, 1, 100), 15); // 15 rupiah: pembulatan ke nol tidak dipakai
        QCOMPARE(lineTotal(999'999'999, 999'999'000, 0), 999'998'999'000'001);
    }

    void allocateDiscount_contohMockup()
    {
        const std::vector<Rupiah> lines{17500, 15000, 30000, 22000, 18500, 16000, 8000};
        QCOMPARE(allocateDiscount(2000, lines), (std::vector<Rupiah>{276, 236, 472, 347, 291, 252, 126}));
        QCOMPARE(allocateDiscount(127000, lines), lines);
        QCOMPARE(allocateDiscount(1, {5, 5, 5}), (std::vector<Rupiah>{1, 0, 0}));
        QCOMPARE(allocateDiscount(0, lines), std::vector<Rupiah>(7, 0));
        QCOMPARE(allocateDiscount(0, {0, 0}), (std::vector<Rupiah>{0, 0}));
        QCOMPARE(allocateDiscount(0, {}), std::vector<Rupiah>{});
    }

    void allocateDiscount_selaluPas_danTidakMelebihiBaris()
    {
        for (Rupiah discount = 0; discount <= 1000; discount += 7) {
            const std::vector<Rupiah> lines{1, 999, 0, 333, 100, 67};
            const auto shares = allocateDiscount(discount, lines);
            Rupiah sum = 0;
            for (size_t i = 0; i < lines.size(); ++i) {
                QVERIFY(shares[i] >= 0 && shares[i] <= lines[i]);
                sum += shares[i];
            }
            QCOMPARE(sum, discount);
        }
    }

    void allocateDiscount_angkaSangatBesar()
    {
        const std::vector<Rupiah> lines{999'998'999'000'001, 999'998'999'000'001};
        const auto shares = allocateDiscount(999'998'999'000'001, lines);
        QCOMPARE(shares[0] + shares[1], 999'998'999'000'001);
        QCOMPARE(shares[0] - shares[1], 1);
    }

    void looksMistyped_batasnya()
    {
        QVERIFY(!looksMistyped(125'000, 125'000));
        QVERIFY(!looksMistyped(125'000, 1'124'999));
        QVERIFY(looksMistyped(125'000, 1'125'000));     // kelebihan satu nol
        QVERIFY(looksMistyped(125'000, 96'385'074));    // barcode 8 angka
        QVERIFY(looksMistyped(3500, 899'000'000'128));  // barcode 13 angka
        QVERIFY(!looksMistyped(8'900'500, 10'000'000)); // satu ikat uang untuk belanja grosir
        QVERIFY(looksMistyped(8'900'500, 89'005'000));
        QVERIFY(!looksMistyped(125'000, 100'000));      // kurang, bukan kelebihan
        QVERIFY(!looksMistyped(0, 999'999));
    }

    void quickCash_nilai()
    {
        QCOMPARE(quickCash(125000), (std::vector<Rupiah>{130000, 150000, 200000}));
        QCOMPARE(quickCash(47500), (std::vector<Rupiah>{50000, 100000}));
        QCOMPARE(quickCash(100000), (std::vector<Rupiah>{110000, 150000, 200000}));
        QCOMPARE(quickCash(1000), (std::vector<Rupiah>{10000, 50000, 100000}));
    }
};

QTEST_APPLESS_MAIN(TstPricing)
#include "tst_pricing.moc"
