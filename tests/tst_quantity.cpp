#include "core/quantity.h"

#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

class TstQuantity : public QObject
{
    Q_OBJECT
private slots:
    void parseQty_berat()
    {
        const QList<std::pair<QString, Milli>> ok{
            {u"0.5"_s, 500},   {u"0,5"_s, 500},     {u".75"_s, 750},           {u",75"_s, 750}, {u"1,25"_s, 1250},
            {u"2"_s, 2000},    {u"1.000"_s, 1000},  {u" 0,333 "_s, 333},       {u"0,001"_s, 1}, {u"2,"_s, 2000},
            {u"999999"_s, 999'999'000}};
        for (const auto &[text, qty] : ok) {
            QCOMPARE(parseQty(text, SellKind::Weight), std::optional<Milli>(qty));
            QCOMPARE(parseQty(text, SellKind::Volume), std::optional<Milli>(qty));
        }
        for (const auto &text : {u""_s, u"0"_s, u"0,000"_s, u"0,0005"_s, u"1.000,5"_s, u"abc"_s, u"-1"_s, u"1000000"_s,
                                 u"999999,5"_s, u"."_s, u"1 2"_s, u"99999999999999999999"_s})
            QVERIFY2(!parseQty(text, SellKind::Weight), qPrintable(text));
    }

    void parseQty_hitungan()
    {
        QCOMPARE(parseQty(u"5"_s, SellKind::Count), std::optional<Milli>(5000));
        QCOMPARE(parseQty(u" 12 "_s, SellKind::Count), std::optional<Milli>(12000));
        for (const auto &text : {u""_s, u"0"_s, u"0,5"_s, u"1.000"_s, u"5,0"_s, u"-3"_s, u"x"_s, u"1000000"_s})
            QVERIFY2(!parseQty(text, SellKind::Count), qPrintable(text));
    }

    void parseQty_nolHanyaKalauBoleh()
    {
        for (const auto kind : {SellKind::Count, SellKind::Weight}) {
            QCOMPARE(parseQty(u"0"_s, kind, true), std::optional<Milli>(0));
            QVERIFY(!parseQty(u""_s, kind, true));
            QVERIFY(!parseQty(u"-1"_s, kind, true));
        }
        QCOMPARE(parseQty(u"0,0"_s, SellKind::Weight, true), std::optional<Milli>(0));
    }

    void formatQty_nilai()
    {
        QCOMPARE(formatQty(500), u"0,5"_s);
        QCOMPARE(formatQty(1000), u"1"_s);
        QCOMPARE(formatQty(333), u"0,333"_s);
        QCOMPARE(formatQty(1), u"0,001"_s);
        QCOMPARE(formatQty(12500), u"12,5"_s);
        QCOMPARE(formatQty(1250), u"1,25"_s);
        QCOMPARE(formatQty(1'250'000), u"1.250"_s);
        QCOMPARE(formatQty(0), u"0"_s);
        QCOMPARE(formatQty(-6000), u"\u22126"_s);
        QCOMPARE(formatQty(-500), u"\u22120,5"_s);
    }
};

QTEST_APPLESS_MAIN(TstQuantity)
#include "tst_quantity.moc"
