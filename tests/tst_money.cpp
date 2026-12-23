#include "core/money.h"

#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

class TstMoney : public QObject
{
    Q_OBJECT
private slots:
    void mulDivRound_setengahKeAtas()
    {
        QCOMPARE(mulDivRound(1, 1, 2), 1);
        QCOMPARE(mulDivRound(4, 1, 10), 0);
        QCOMPARE(mulDivRound(5, 1, 10), 1);
        QCOMPARE(mulDivRound(1, 1, 3), 0);
        QCOMPARE(mulDivRound(2, 1, 3), 1);
        QCOMPARE(mulDivRound(30000, 500, 1000), 15000);
        QCOMPARE(mulDivRound(0, 500, 1000), 0);
    }

    void mulDivRound_angkaSangatBesar()
    {
        QCOMPARE(mulDivRound(999'999'999, 999'999'000, 1000), 999'998'999'000'001);
        QCOMPARE(mulDivRound(999'998'999'000'001, 999'999'000, 999'999'000), 999'998'999'000'001);
    }

    void roundToStep_nilai()
    {
        QCOMPARE(roundToStep(10545, 100), 10500);
        QCOMPARE(roundToStep(10550, 100), 10600);
        QCOMPARE(roundToStep(10249, 500), 10000);
        QCOMPARE(roundToStep(10250, 500), 10500);
        QCOMPARE(roundToStep(49, 100), 49); // hasil nol: pakai angka semula
        QCOMPARE(roundToStep(123, 0), 123);
        QCOMPARE(roundToStep(123, 1), 123);
        QCOMPARE(roundToStep(0, 100), 0);
    }

    void formatRupiah_nilai()
    {
        QCOMPARE(formatRupiah(125000), u"125.000"_s);
        QCOMPARE(formatRupiah(125000, true), u"Rp125.000"_s);
        QCOMPARE(formatRupiah(-2000), u"\u22122.000"_s);
        QCOMPARE(formatRupiah(-2000, true), u"\u2212Rp2.000"_s);
        QCOMPARE(formatRupiah(0), u"0"_s);
        QCOMPARE(formatRupiah(999), u"999"_s);
        QCOMPARE(formatRupiah(999'998'999'000'001), u"999.998.999.000.001"_s);
    }

    void parseRupiah_nilai()
    {
        for (const auto &s : {u"3500"_s, u"3.500"_s, u"3,500"_s, u"Rp 3.500"_s, u" Rp3.500 "_s, u"rp3500"_s})
            QCOMPARE(parseRupiah(s), std::optional<Rupiah>(3500));
        QCOMPARE(parseRupiah(u"1.000.000"), std::optional<Rupiah>(1000000));
        QCOMPARE(parseRupiah(u"0"), std::optional<Rupiah>(0));
        QCOMPARE(parseRupiah(u"999999999999"), std::optional<Rupiah>(999'999'999'999));
        for (const auto &s : {u""_s, u"Rp"_s, u"12a"_s, u"-5"_s, u"3.50"_s, u"1.0000"_s, u"1.000,000"_s, u".500"_s,
                              u"1.000."_s, u"1000000000000"_s, u"99999999999999999999999"_s})
            QVERIFY2(!parseRupiah(s), qPrintable(s));
    }
};

QTEST_APPLESS_MAIN(TstMoney)
#include "tst_money.moc"
