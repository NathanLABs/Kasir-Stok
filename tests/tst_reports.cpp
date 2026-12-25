// Angka laporan: omzet, laba, cara bayar, dan barang terjual selalu saling cocok.
#include "support.h"

#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

const DateRange kDay23{{2026, 12, 23}, {2026, 12, 23}};
const DateRange kDay24{{2026, 12, 24}, {2026, 12, 24}};
const DateRange kBoth{{2026, 12, 23}, {2026, 12, 24}};

template <class Row, class Member>
Rupiah sumOf(const QList<Row> &rows, Member member)
{
    Rupiah total = 0;
    for (const auto &row : rows)
        total += row.*member;
    return total;
}

using Methods = std::array<Rupiah, 4>;

} // namespace

class TstReports : public QObject
{
    Q_OBJECT
private slots:
    void satuHariContoh()
    {
        Shop shop;
        const auto day = shop.sampleDay();
        const auto s = shop.reports->summary(kDay23);
        QCOMPARE(s.revenue, 562'000);
        QCOMPARE(s.profit, 61'950);
        QCOMPARE(s.returned, 16'000);
        QCOMPARE(s.sales, 5);
        QCOMPARE(s.voided, 1);
        QCOMPARE(s.average(), 112'400);
        QCOMPARE(s.profitPermille(), std::optional(110));
        QCOMPARE(shop.reports->methods(kDay23), (Methods{274'000, 34'000, 194'000, 60'000}));
        QCOMPARE(shop.shifts->current()->expected, 479'000);
        QCOMPARE(debtOf(*shop.db, day.ani), 35'000);

        const auto items = shop.reports->items(kDay23);
        QCOMPARE(items.size(), 9);
        QCOMPARE(items[0].name, u"Beras ramos"_s);
        QCOMPARE(items[0].unit, u"kg"_s);
        QCOMPARE(items[0].qty, 17'000);
        QCOMPARE(items[0].revenue, 254'528);
        QCOMPARE(items[1].name, u"Mi goreng instan"_s);
        QCOMPARE(items[1].qty, 40'000); // 5 pcs, satu dus isi 40, dan 5 pcs yang kembali
        QCOMPARE(items[1].revenue, 129'224);
        QCOMPARE(items[2].revenue, 87'653);
        QCOMPARE(sumOf(items, &ItemSales::revenue), 562'000);
        QCOMPARE(sumOf(items, &ItemSales::profit), 61'950);
        QCOMPARE(shop.reports->items(kDay23, 2).size(), 2);

        const auto points = shop.reports->points(kDay23);
        QCOMPARE(points.size(), 1);
        QCOMPARE(points.first().start, QDate(2026, 12, 23));
        QCOMPARE(points.first().revenue, 562'000);
        QCOMPARE(points.first().profit, 61'950);
        QCOMPARE(points.first().sales, 5);
        QCOMPARE(shop.reports->lastDay(), QDate(2026, 12, 23));
        QCOMPARE(shop.verifyAll(), QString());
    }

    void daftarTransaksi()
    {
        Shop shop;
        shop.sampleDay();
        const auto rows = shop.reports->ledger(kDay23);
        QCOMPARE(rows.size(), 7); // enam penjualan dan satu retur
        QCOMPARE(sumOf(rows, &LedgerRow::revenue), 562'000);
        QCOMPARE(rows[0].number, 1);
        QCOMPARE(rows[0].total, 125'000);
        QCOMPARE(rows[0].cashier, u"Rina"_s);
        QVERIFY(rows[0].items.startsWith(u"Mi goreng instan, Telur ayam"_s));
        QCOMPARE(rows[2].kind, LedgerRow::Kind::Void);
        QCOMPARE(rows[2].total, 34'500);
        QCOMPARE(rows[2].revenue, 0);
        QCOMPARE(rows[5].method, PayMethod::Debt);
        QCOMPARE(rows[5].customer, u"Bu Ani"_s);
        const auto &back = rows[6];
        QCOMPARE(back.kind, LedgerRow::Kind::Return);
        QCOMPARE(back.number, 5); // nomor transaksi asalnya
        QCOMPARE(back.saleDay, QDate(2026, 12, 23));
        QCOMPARE(back.revenue, -16'000);
        QCOMPARE(back.items, u"Mi goreng instan"_s);
        QCOMPARE(back.method, PayMethod::Cash);
        for (qsizetype i = 1; i < rows.size(); ++i)
            QVERIFY(rows[i - 1].at <= rows[i].at);
    }

    void returBesoknya()
    {
        Shop shop;
        const auto day = shop.sampleDay(SampleDay::WithoutReturn);
        shop.clock.t = at("2026-12-24T09:00:00");
        shop.returnFrom(day.dus, "mi", 5000);
        const auto first = shop.reports->summary(kDay23), second = shop.reports->summary(kDay24);
        QCOMPARE(first.revenue, 578'000);
        QCOMPARE(first.returned, 0);
        QCOMPARE(second.revenue, -16'000);
        QCOMPARE(second.profit, -1250);
        QCOMPARE(second.sales, 0);
        QCOMPARE(second.average(), 0);
        QVERIFY(!second.profitPermille());
        QCOMPARE(shop.reports->methods(kDay24), (Methods{-16'000, 0, 0, 0}));
        QCOMPARE(shop.reports->summary(kBoth).revenue, 562'000);
        QCOMPARE(shop.reports->lastDay(), QDate(2026, 12, 24));
        QCOMPARE(shop.reports->items(kDay24).first().qty, -5000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void omzetNolDanMinus()
    {
        Shop shop;
        const auto day = shop.sampleDay(SampleDay::WithoutReturn);
        shop.clock.t = at("2026-12-24T09:00:00");
        shop.sell(shop.cart({{"kopi", 1000}}), PayMethod::Qris); // 16.000
        shop.returnFrom(day.dus, "mi", 5000);                    // 16.000
        const auto zero = shop.reports->summary(kDay24);
        QCOMPARE(zero.revenue, 0);
        QCOMPARE(zero.average(), 0);
        QVERIFY(!zero.profitPermille());
        QCOMPARE(shop.reports->methods(kDay24), (Methods{-16'000, 16'000, 0, 0}));

        shop.clock.t = at("2026-12-25T09:00:00");
        shop.sell(shop.cart({{"teh", 1000}})); // 4.000
        shop.returnFrom(day.dus, "mi", 5000);
        const auto loss = shop.reports->summary({{2026, 12, 25}, {2026, 12, 25}});
        QCOMPARE(loss.revenue, -12'000);
        QCOMPARE(loss.average(), -12'000);
        QVERIFY(!loss.profitPermille());
        QCOMPARE(shop.verifyAll(), QString());
    }

    void labaMinus_tetapPunyaPersen()
    {
        Shop shop;
        shop.seedMockItems();
        auto cart = shop.cart({{"mi", 10'000}}); // 35.000, modal 29.500
        cart.discount = 10'000;
        cart.discountApprovedBy = shop.ownerId;
        shop.sell(cart);
        const auto s = shop.reports->summary(kDay23);
        QCOMPARE(s.revenue, 25'000);
        QCOMPARE(s.profit, -4500);
        QCOMPARE(s.profitPermille(), std::optional(-180));
    }

    void dibatalkanBesoknya()
    {
        Shop shop;
        const auto day = shop.sampleDay();
        shop.clock.t = at("2026-12-24T08:00:00");
        QVERIFY(shop.sales->voidSale(day.qris, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner()).ok());
        QCOMPARE(shop.reports->summary(kDay23).revenue, 528'000); // tidak dihitung di tanggal mana pun
        QCOMPARE(shop.reports->summary(kDay23).voided, 2);
        QCOMPARE(shop.reports->summary(kDay24).revenue, 0);
        QCOMPARE(shop.reports->methods(kDay23)[1], 0);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void cicilan_bukanOmzet()
    {
        Shop shop;
        const auto day = shop.sampleDay();
        QVERIFY(shop.customers->payInstallment(day.ani, 35'000, PayMethod::Cash, shop.cashier()).ok());
        QVERIFY(shop.customers->correctDebt(day.ani, 200'000, u"Kasbon lama"_s, shop.owner()).ok());
        QCOMPARE(shop.reports->summary(kDay23).revenue, 562'000);
        QCOMPARE(shop.reports->methods(kDay23), (Methods{274'000, 34'000, 194'000, 60'000}));
    }

    void perHariDanPerBulan()
    {
        Shop shop;
        shop.sampleDay();
        shop.clock.t = at("2026-12-01T10:00:00"); // jamnya pernah salah, dan Pemilik mengizinkan
        QVERIFY(shop.sales->finalize(shop.cart({{"mi", 1000}}), {PayMethod::Cash, 3500}, {3500, true}, shop.owner()).ok());
        shop.clock.t = at("2026-11-30T10:00:00");
        QVERIFY(shop.sales->finalize(shop.cart({{"mi", 2000}}), {PayMethod::Cash, 7000}, {7000, true}, shop.owner()).ok());

        const DateRange month{{2026, 12, 1}, {2026, 12, 31}};
        QVERIFY(!month.monthly());
        const auto days = shop.reports->points(month);
        QCOMPARE(days.size(), 31);
        QCOMPARE(days[0].start, QDate(2026, 12, 1));
        QCOMPARE(days[0].revenue, 3500);
        QCOMPARE(days[1].revenue, 0); // hari tanpa penjualan tetap ada
        QCOMPARE(days[22].revenue, 562'000);
        QCOMPARE(sumOf(days, &ReportPoint::revenue), shop.reports->summary(month).revenue);
        QCOMPARE(sumOf(days, &ReportPoint::profit), shop.reports->summary(month).profit);

        const DateRange longer{{2026, 11, 30}, {2026, 12, 31}};
        QVERIFY(longer.monthly());
        const auto months = shop.reports->points(longer);
        QCOMPARE(months.size(), 2);
        QCOMPARE(months[0].start, QDate(2026, 11, 30)); // bulan pertama mulai dari awal rentangnya
        QCOMPARE(months[0].revenue, 7000);
        QCOMPARE(months[1].start, QDate(2026, 12, 1));
        QCOMPARE(months[1].revenue, 565'500);
        QCOMPARE(months[1].sales, 6);

        QCOMPARE(shop.reports->points({{2025, 2, 15}, {2026, 2, 14}}).size(), 13);
    }

    void rentangTerbalikDanKosong()
    {
        Shop shop;
        shop.sampleDay();
        for (const auto &range : {DateRange{{2026, 12, 24}, {2026, 12, 22}}, DateRange{{2020, 1, 1}, {2020, 1, 7}}, DateRange{}}) {
            const auto s = shop.reports->summary(range);
            QCOMPARE(s.revenue, 0);
            QCOMPARE(s.average(), 0);
            QVERIFY(!s.profitPermille());
            QCOMPARE(shop.reports->methods(range), Methods{});
            QVERIFY(shop.reports->items(range).isEmpty());
            QVERIFY(shop.reports->ledger(range).isEmpty());
        }
        QVERIFY(shop.reports->points({{2026, 12, 24}, {2026, 12, 22}}).isEmpty());
        QCOMPARE(shop.reports->points({{2020, 1, 1}, {2020, 1, 7}}).size(), 7);
        Shop empty;
        QVERIFY(!empty.reports->lastDay().isValid());
        QCOMPARE(empty.verifyAll(), QString());
    }

    void barangDigantiNama()
    {
        Shop shop;
        shop.sampleDay();
        const auto item = *shop.catalog->item(shop.id("beras"));
        QVERIFY(shop.catalog->saveItem({item.id, u"Beras pandan"_s, item.categoryId, item.kind, item.lowQty, item.units}, shop.owner()).ok());
        shop.sell(shop.cart({{"beras", 1000}}));
        const auto items = shop.reports->items(kDay23);
        QCOMPARE(items.size(), 9); // tetap satu barang
        QCOMPARE(items[0].name, u"Beras pandan"_s);
        QCOMPARE(items[0].qty, 18'000);
    }

    void data01_ikutTerhitung()
    {
        OldShop old;
        auto db = Database::open(old.path).take();
        const ReportService reports(*db);
        const auto s = reports.summary(kDay23);
        QCOMPARE(s.revenue, 481'000);
        QCOMPARE(s.sales, 4);
        QCOMPARE(s.voided, 1);
        QCOMPARE(reports.methods(kDay23), (Methods{253'000, 34'000, 194'000, 0}));
        QCOMPARE(sumOf(reports.items(kDay23), &ItemSales::revenue), 481'000);
        QCOMPARE(sumOf(reports.ledger(kDay23), &LedgerRow::revenue), 481'000);
    }

    // Penjualan versi 0.1 dibatalkan, diretur, dan dilanjutkan di versi ini.
    void data01_dilanjutkan()
    {
        OldShop old;
        Shop shop;
        shop.adopt(old);
        QCOMPARE(shop.verifyAll(), QString());
        shop.clock.t = at("2026-12-24T08:00:00");
        const auto shift = shop.shifts->open(500'000, shop.cashier()).value();
        QVERIFY(shop.sales->voidSale(1, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner()).ok()); // 125.000 tunai
        shop.returnFrom(5, "mi", 5000);                                                                  // 16.000
        shop.sell(shop.cart({{"mi", 1000}}));
        QCOMPARE(shop.shifts->totals(shift).expected(), 500'000 - 125'000 - 16'000 + 3500);
        QCOMPARE(shop.reports->summary(kBoth).revenue, 481'000 - 125'000 - 16'000 + 3500);
        QCOMPARE(shop.verifyAll(), QString());
    }
};

QTEST_GUILESS_MAIN(TstReports)
#include "tst_reports.moc"
