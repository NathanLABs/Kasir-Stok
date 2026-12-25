#include "support.h"

#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

ErrorCode codeOf(const auto &result)
{
    return result.ok() ? ErrorCode::Count : result.error().code;
}

struct Till : Shop
{
    Till() { seedMockItems(); }

    void openWith(Rupiah opening) { QVERIFY(shifts->open(opening, cashier()).ok()); }
    ShiftTotals totals() const { return shifts->totals(shifts->current()->id); }
    qint64 rows(const QString &table) const { return number(u"SELECT count(*) FROM "_s + table); }
};

} // namespace

class TstShifts : public QObject
{
    Q_OBJECT
private slots:
    void sehari_hitungannyaTepat()
    {
        Till shop;
        shop.openWith(200'000);
        shop.sell(shop.mockCart(), PayMethod::Cash, 150'000);
        shop.sell(shop.cart({{"gas", 1000}, {"galon", 2000}}), PayMethod::Qris);
        shop.sell(shop.cart({{"beras", 10000}, {"minyak", 2000}}), PayMethod::Transfer);
        const auto wrong = shop.sell(shop.cart({{"deterjen", 1000}, {"sabun", 3000}}));
        QVERIFY(shop.sales->voidSale(wrong.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.approvedByOwner()).ok());
        QVERIFY(shop.shifts->addCash(CashKind::In, 50'000, u"  Tukar uang  kecil "_s, shop.cashier()).ok());
        QVERIFY(shop.shifts->addCash(CashKind::Out, 20'000, u"Beli es batu"_s, shop.cashier()).ok());

        const auto totals = shop.totals();
        QCOMPARE(totals.opening, 200'000);
        QCOMPARE(totals.sales, 159'500);
        QCOMPARE(totals.installments, 0);
        QCOMPARE(totals.in, 50'000);
        QCOMPARE(totals.out, 20'000);
        QCOMPARE(totals.refunds, 34'500);
        QCOMPARE(totals.expected(), 355'000);

        const auto id = shop.shifts->current()->id;
        const auto moves = shop.shifts->handMoves(id);
        QCOMPARE(moves.size(), 2);
        QCOMPARE(moves[0].amount, 50'000);
        QCOMPARE(moves[0].note, u"Tukar uang kecil"_s);
        QCOMPARE(moves[1].kind, CashKind::Out);
        QCOMPARE(moves[1].amount, -20'000);
        QCOMPARE(moves[1].userName, u"Rina"_s);

        const auto count = shop.shifts->count(354'000, shop.cashier());
        QVERIFY(count.ok());
        QCOMPARE(count.value().expected, 355'000);
        QCOMPARE(count.value().difference, -1000);
        shop.clock.t = at("2026-12-23T21:05:00");
        QVERIFY(shop.shifts->close(354'000, 355'000, u" Receh kurang "_s, shop.owner()).ok());

        QVERIFY(!shop.shifts->current());
        const auto closed = shop.shifts->closed();
        QCOMPARE(closed.size(), 1);
        QCOMPARE(closed.first().id, id);
        QCOMPARE(closed.first().openedBy, u"Rina"_s);
        QCOMPARE(closed.first().closedBy, u"Bu Siti"_s);
        QCOMPARE(closed.first().openedAt, at("2026-12-23T07:00:00"));
        QCOMPARE(closed.first().closedAt, std::optional(at("2026-12-23T21:05:00")));
        QCOMPARE(closed.first().opening, 200'000);
        QCOMPARE(closed.first().expected, 355'000);
        QCOMPARE(closed.first().counted, 354'000);
        QCOMPARE(closed.first().difference(), -1000);
        QCOMPARE(closed.first().counts, 1);
        QCOMPARE(closed.first().note, u"Receh kurang"_s);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void belumDibuka_tetapTersimpan()
    {
        Till shop;
        QVERIFY(!shop.shifts->current());
        shop.sell(shop.cart({{"mi", 1000}}));
        QCOMPARE(shop.number(u"SELECT count(*) FROM cash_moves WHERE shift_id IS NULL AND amount = 3500"_s), 1);
        shop.openWith(10'000);
        QCOMPARE(shop.totals().expected(), 10'000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void adaTransaksiSetelahDihitung()
    {
        Till shop;
        shop.openWith(100'000);
        const auto seen = shop.shifts->count(100'000, shop.cashier()).value().expected;
        QCOMPARE(seen, 100'000);
        shop.sell(shop.cart({{"mi", 2000}}));
        QCOMPARE(codeOf(shop.shifts->close(100'000, seen, {}, shop.cashier())), ErrorCode::ShiftChanged);
        QVERIFY(shop.shifts->current());

        QCOMPARE(shop.shifts->count(107'000, shop.cashier()).value().difference, 0);
        QVERIFY(shop.shifts->close(107'000, 107'000, {}, shop.cashier()).ok());
        QCOMPARE(shop.shifts->closed().first().counts, 2);
        QCOMPARE(shop.shifts->closed().first().difference(), 0);
        QCOMPARE(shop.number(u"SELECT count(*) FROM audit_log WHERE action = 'shift.count'"_s), 2);
    }

    void batalSetelahDitutup()
    {
        Till shop;
        shop.openWith(0);
        const auto sale = shop.sell(shop.cart({{"deterjen", 1000}, {"sabun", 3000}}));
        QVERIFY(shop.shifts->close(34'500, 34'500, {}, shop.cashier()).ok());
        const auto before = shop.shifts->closed().first();

        shop.clock.t = shop.clock.t.addDays(1);
        shop.openWith(100'000);
        QVERIFY(shop.sales->voidSale(sale.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner()).ok());
        QCOMPARE(shop.totals().refunds, 34'500);
        QCOMPARE(shop.totals().expected(), 65'500);
        const auto after = shop.shifts->closed().first();
        QCOMPARE(after.expected, before.expected);
        QCOMPARE(after.counted, before.counted);
        QCOMPARE(shop.shifts->totals(after.id).expected(), 34'500);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void batalQris()
    {
        Till shop;
        shop.openWith(100'000);
        const auto first = shop.sell(shop.cart({{"gas", 1000}, {"galon", 2000}}), PayMethod::Qris);
        const auto second = shop.sell(shop.cart({{"gas", 1000}, {"galon", 2000}}), PayMethod::Qris);
        QVERIFY(shop.sales->voidSale(first.saleId, VoidReason::WrongItem, {}, PayMethod::Transfer, shop.owner()).ok());
        QCOMPARE(shop.totals().expected(), 100'000);
        QVERIFY(shop.sales->voidSale(second.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner()).ok());
        QCOMPARE(shop.totals().expected(), 66'000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void lewatTengahMalam()
    {
        Till shop;
        shop.clock.t = at("2026-12-23T16:00:00");
        shop.openWith(50'000);
        shop.clock.t = at("2026-12-24T00:30:00");
        shop.sell(shop.cart({{"mi", 1000}}));
        const auto shift = shop.shifts->current();
        QCOMPARE(shift->openedAt.date(), QDate(2026, 12, 23));
        QCOMPARE(shift->expected, 53'500);
        QCOMPARE(shop.number(u"SELECT count(*) FROM cash_moves WHERE day = '2026-12-24' AND shift_id = "_s + QString::number(shift->id)), 1);
    }

    void dibukaDuaKali()
    {
        Till shop;
        shop.openWith(10'000);
        QCOMPARE(codeOf(shop.shifts->open(20'000, shop.cashier())), ErrorCode::ShiftAlreadyOpen);
        QCOMPARE(shop.shifts->current()->opening, 10'000);
    }

    void tanpaKasirBuka()
    {
        Till shop;
        QCOMPARE(codeOf(shop.shifts->addCash(CashKind::Out, 5000, u"Es batu"_s, shop.cashier())), ErrorCode::ShiftNotOpen);
        QCOMPARE(codeOf(shop.shifts->count(0, shop.cashier())), ErrorCode::ShiftNotOpen);
        QCOMPARE(codeOf(shop.shifts->close(0, 0, {}, shop.cashier())), ErrorCode::ShiftNotOpen);
        QCOMPARE(shop.rows(u"cash_moves"_s), 0);
        QCOMPARE(shop.rows(u"shifts"_s), 0);
    }

    void isianSalah()
    {
        Till shop;
        QCOMPARE(codeOf(shop.shifts->open(-1, shop.cashier())), ErrorCode::AmountRequired);
        QCOMPARE(codeOf(shop.shifts->open(kMaxPrice + 1, shop.cashier())), ErrorCode::AmountTooHigh);
        shop.openWith(0);
        const auto add = [&](Rupiah amount, const QString &note) { return codeOf(shop.shifts->addCash(CashKind::Out, amount, note, shop.cashier())); };
        QCOMPARE(add(0, u"x"_s), ErrorCode::AmountRequired);
        QCOMPARE(add(-5000, u"x"_s), ErrorCode::AmountRequired);
        QCOMPARE(add(kMaxPrice + 1, u"x"_s), ErrorCode::AmountTooHigh);
        QCOMPARE(add(5000, u"   "_s), ErrorCode::NoteRequired);
        QCOMPARE(codeOf(shop.shifts->count(-1, shop.cashier())), ErrorCode::AmountRequired);
        QCOMPARE(codeOf(shop.shifts->close(-1, 0, {}, shop.cashier())), ErrorCode::AmountRequired);
        QCOMPARE(shop.shifts->current()->counts, 0);
        QCOMPARE(shop.rows(u"cash_moves"_s), 0);
    }

    void setelahDitutup_tidakBerubah()
    {
        Till shop;
        shop.openWith(10'000);
        shop.sell(shop.cart({{"mi", 1000}}));
        QVERIFY(shop.shifts->close(13'000, 13'500, {}, shop.cashier()).ok());
        const auto text = [&] { return shop.db ? shop.number(u"SELECT expected * 1000000 + counted FROM shifts WHERE id = 1"_s) : 0; };
        const auto before = text();
        shop.sell(shop.cart({{"mi", 1000}}));
        shop.openWith(5000);
        QVERIFY(shop.shifts->addCash(CashKind::Out, 1000, u"Parkir"_s, shop.cashier()).ok());
        QCOMPARE(text(), before);
        QCOMPARE(shop.shifts->closed().size(), 1);
        QCOMPARE(shop.totals().expected(), 4000);
        shop.reopenDb();
        QCOMPARE(shop.totals().expected(), 4000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void totalNol_tidakAdaBarisnya()
    {
        Till shop;
        shop.openWith(0);
        auto cart = shop.cart({{"mi", 1000}});
        cart.discount = 3500;
        const auto free = shop.sell(cart);
        QCOMPARE(free.total, 0);
        QVERIFY(shop.sales->voidSale(free.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner()).ok());
        QCOMPARE(shop.rows(u"cash_moves"_s), 0);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void laciGagalDicatat_penjualanBatalSemua()
    {
        Till shop;
        shop.openWith(0);
        QVERIFY(shop.exec(u"CREATE TRIGGER uji BEFORE INSERT ON cash_moves BEGIN SELECT RAISE(ABORT, 'uji'); END"_s));
        const auto cart = shop.cart({{"mi", 1000}});
        QCOMPARE(codeOf(shop.sales->finalize(cart, {PayMethod::Cash, 3500}, {3500}, shop.cashier())), ErrorCode::SaveFailed);
        QCOMPARE(shop.rows(u"sales"_s), 0);
        QCOMPARE(shop.state("mi").qty, 96'000);
        QVERIFY(shop.exec(u"DROP TRIGGER uji"_s));
        const auto sale = shop.sales->finalize(cart, {PayMethod::Cash, 3500}, {3500}, shop.cashier());
        QVERIFY(sale.ok());
        QVERIFY(shop.exec(u"CREATE TRIGGER uji BEFORE INSERT ON cash_moves BEGIN SELECT RAISE(ABORT, 'uji'); END"_s));
        QCOMPARE(codeOf(shop.sales->voidSale(sale.value().saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner())), ErrorCode::SaveFailed);
        QCOMPARE(shop.rows(u"voids"_s), 0);
        QCOMPARE(shop.state("mi").qty, 95'000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void modalAwal_kapanDitanya()
    {
        Till shop;
        QVERIFY(shop.shifts->wantsOpening());
        shop.openWith(5000);
        QVERIFY(!shop.shifts->wantsOpening());
        QVERIFY(shop.shifts->close(5000, 5000, {}, shop.cashier()).ok());
        QVERIFY(shop.shifts->wantsOpening());
        QVERIFY(shop.shifts->skipOpening().ok());
        QVERIFY(!shop.shifts->wantsOpening());
        shop.clock.t = shop.clock.t.addDays(1);
        QVERIFY(shop.shifts->wantsOpening());
        QVERIFY(shop.settings->setCashier({100, 5000, true, false}).ok());
        QVERIFY(!shop.shifts->wantsOpening());
    }

    void yangDitutup_terbaruDulu()
    {
        Till shop;
        for (int i = 1; i <= 3; ++i) {
            shop.openWith(i * 1000);
            QVERIFY(shop.shifts->close(i * 1000, i * 1000, {}, shop.cashier()).ok());
        }
        const auto closed = shop.shifts->closed(2);
        QCOMPARE(closed.size(), 2);
        QCOMPARE(closed[0].opening, 3000);
        QCOMPARE(closed[1].opening, 2000);
        QCOMPARE(shop.shifts->shift(closed[1].id)->opening, 2000);
        QVERIFY(!shop.shifts->shift(99));
    }
};

QTEST_GUILESS_MAIN(TstShifts)
#include "tst_shifts.moc"
