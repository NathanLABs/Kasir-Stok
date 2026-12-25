#include "support.h"

#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

ErrorCode codeOf(const Result<SaleResult> &r)
{
    return r.ok() ? ErrorCode::Count : r.error().code;
}

// Isi database yang tidak boleh berubah kalau penjualan gagal.
QList<qint64> snapshot(const Shop &shop)
{
    QList<qint64> values;
    for (const auto &sql : {u"SELECT count(*) FROM sales"_s, u"SELECT count(*) FROM sale_lines"_s,
                            u"SELECT count(*) FROM payments"_s, u"SELECT count(*) FROM stock_moves"_s,
                            u"SELECT count(*) FROM drafts"_s, u"SELECT sum(stock_qty) FROM items"_s,
                            u"SELECT sum(stock_value) FROM items"_s})
        values << shop.number(sql);
    return values;
}

} // namespace

class TstSales : public QObject
{
    Q_OBJECT
private slots:
    void contohMockup()
    {
        Shop shop;
        shop.seedMockItems();
        const auto cart = shop.mockCart();
        const auto priced = shop.sales->price(cart);
        QCOMPARE(priced.subtotal, 127000);
        QCOMPARE(priced.discount, 2000);
        QCOMPARE(priced.total, 125000);
        QCOMPARE(priced.lines[1].amount, 15000);
        QCOMPARE(priced.lines[1].itemName, u"Telur ayam"_s);

        const auto r = shop.sales->finalize(cart, {PayMethod::Cash, 150000}, {125000}, shop.cashier());
        QVERIFY(r.ok());
        QCOMPARE(r.value().number, 1);
        QCOMPARE(r.value().day, u"2026-12-23"_s);
        QCOMPARE(r.value().total, 125000);
        QCOMPARE(r.value().change, 25000);
        QCOMPARE(shop.state("mi").qty, 91000);
        QCOMPARE(shop.state("telur").qty, 12000);
        QCOMPARE(shop.number(u"SELECT sum(cost) FROM sale_lines"_s), 111900);
        QCOMPARE(shop.number(u"SELECT sum(discount_share) FROM sale_lines"_s), 2000);
        QCOMPARE(shop.number(u"SELECT user_id FROM sales"_s), shop.cashierId);
        QCOMPARE(shop.number(u"SELECT tendered FROM payments"_s), 150000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void timbangan_dibulatkanMenurutPengaturan()
    {
        Shop shop;
        shop.seedMockItems();
        const auto total = [&](Rupiah step) {
            [&] { QVERIFY(shop.settings->setCashier({step, 5000, true}).ok()); }();
            return shop.sales->price(shop.cart({{"gula", 1250}})).total; // 23.125
        };
        QCOMPARE(total(0), 23125);
        QCOMPARE(total(100), 23100);
        QCOMPARE(total(500), 23000);
        // Kemasan selalu utuh, jadi harganya tidak dibulatkan.
        QVERIFY(shop.exec(u"UPDATE item_units SET price = 360030 WHERE name = 'karung'"_s));
        QCOMPARE(shop.sales->price(shop.cart({{"beras/karung", 1000}})).total, 360030);
    }

    void jualPerDus_mengurangiPcs()
    {
        Shop shop;
        shop.seedMockItems();
        const auto r = shop.sell(shop.cart({{"mi/dus", 1000}}));
        QCOMPARE(r.total, 128000);
        QCOMPARE(shop.state("mi").qty, 56000);
        QCOMPARE(shop.number(u"SELECT base_qty FROM sale_lines"_s), 40000);
        QCOMPARE(shop.number(u"SELECT cost FROM sale_lines"_s), 118000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void duaSatuan_stokDijumlahkan()
    {
        Shop shop;
        shop.seedMockItems();
        const auto cart = shop.cart({{"mi/dus", 2000}, {"mi", 20000}}); // 80 + 20 = 100, stok 96
        const auto before = snapshot(shop);
        const auto priced = shop.sales->price(cart);
        QVERIFY(!priced.lines[0].enoughStock && !priced.lines[1].enoughStock);
        const auto r = shop.sales->finalize(cart, {PayMethod::Cash, 1'000'000}, {priced.total}, shop.cashier());
        QCOMPARE(codeOf(r), ErrorCode::OutOfStock);
        QCOMPARE(r.error().args, (QStringList{u"Mi goreng instan"_s, u"96 pcs"_s}));
        QCOMPARE(snapshot(shop), before);
        const auto check = shop.sales->checkQty(cart, shop.id("mi"));
        QCOMPARE(check.error().code, ErrorCode::OutOfStock);
        QVERIFY(shop.sales->checkQty(shop.cart({{"mi/dus", 2000}, {"mi", 16000}}), shop.id("mi")).ok());
    }

    void stokPas_habisTerjual()
    {
        Shop shop;
        shop.seedMockItems();
        shop.sell(shop.cart({{"air", 4000}}));
        QCOMPARE(shop.state("air").qty, 0);
        QCOMPARE(shop.state("air").value, 0);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void uangKurang()
    {
        Shop shop;
        shop.seedMockItems();
        const auto before = snapshot(shop);
        const auto r = shop.sales->finalize(shop.mockCart(), {PayMethod::Cash, 120000}, {125000}, shop.cashier());
        QCOMPARE(codeOf(r), ErrorCode::TenderedTooLow);
        QCOMPARE(r.error().args, QStringList{u"5.000"_s});
        QCOMPARE(snapshot(shop), before);
    }

    void qris_tanpaKembalian()
    {
        Shop shop;
        shop.seedMockItems();
        const auto r = shop.sales->finalize(shop.mockCart(), {PayMethod::Qris, 0}, {125000}, shop.cashier());
        QVERIFY(r.ok());
        QCOMPARE(r.value().change, 0);
        QCOMPARE(shop.number(u"SELECT tendered FROM payments"_s), 125000);
        QCOMPARE(shop.number(u"SELECT method FROM payments"_s), 1);
    }

    void kasbon_denganUangMuka()
    {
        CreditShop shop;
        const auto r = shop.sellOnCredit(shop.groceries(), shop.ani, 37'000);
        QCOMPARE(r.total, 97'000);
        QCOMPARE(r.debt, 60'000);
        QCOMPARE(r.change, 0);
        QCOMPARE(debtOf(*shop.db, shop.ani), 60'000);
        QCOMPARE(shop.number(u"SELECT count(*) FROM payments"_s), 2);
        QCOMPARE(shop.number(u"SELECT amount FROM payments WHERE method = 0"_s), 37'000);
        QCOMPARE(shop.number(u"SELECT amount FROM payments WHERE method = 3"_s), 60'000);
        QCOMPARE(shop.shifts->totals(shop.shiftId).sales, 37'000);

        const auto rows = shop.sales->list(u"2026-12-23"_s);
        QCOMPARE(rows.size(), 1); // dua cara bayar tetap satu transaksi
        QCOMPARE(rows.first().method, PayMethod::Debt);
        QCOMPARE(rows.first().customer, u"Bu Ani"_s);
        QCOMPARE(rows.first().total, 97'000);
        const auto receipt = shop.sales->receipt(r.saleId);
        QCOMPARE(receipt->method, PayMethod::Debt);
        QCOMPARE(receipt->customer, u"Bu Ani"_s);
        QCOMPARE(receipt->debt, 60'000);
        QCOMPARE(receipt->tendered, 37'000);
        QCOMPARE(receipt->change, 0);
        const auto entry = shop.customers->entries(shop.ani).first();
        QCOMPARE(entry.kind, DebtKind::Sale);
        QCOMPARE(entry.saleNumber, std::optional(1));
        QCOMPARE(entry.saleDay, u"2026-12-23"_s);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void kasbon_tanpaUangMuka()
    {
        CreditShop shop;
        const auto r = shop.sellOnCredit(shop.groceries(), shop.ani);
        QCOMPARE(r.debt, 97'000);
        QCOMPARE(shop.number(u"SELECT count(*) FROM payments"_s), 1);
        QCOMPARE(shop.number(u"SELECT count(*) FROM cash_moves"_s), 0);
        QCOMPARE(shop.sales->receipt(r.saleId)->tendered, 0);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void kasbon_ditolak()
    {
        CreditShop shop;
        const auto before = snapshot(shop);
        const auto pay = [&](std::optional<qint64> customer, Rupiah down) {
            return codeOf(shop.sales->finalize(shop.groceries(), {PayMethod::Debt, down, customer}, {97'000}, shop.cashier()));
        };
        QCOMPARE(pay({}, 0), ErrorCode::CustomerRequired);
        QCOMPARE(pay(shop.ani, 97'000), ErrorCode::NothingOwed);
        QCOMPARE(pay(shop.ani, 100'000), ErrorCode::NothingOwed);
        QCOMPARE(pay(shop.ani, -1), ErrorCode::AmountRequired);
        QCOMPARE(pay(99, 0), ErrorCode::SaveFailed); // pelanggannya tidak ada
        QCOMPARE(snapshot(shop), before);
        QCOMPARE(debtOf(*shop.db, shop.ani), 0);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void kasbon_ditekanDuaKali()
    {
        CreditShop shop;
        const auto cart = shop.groceries();
        const auto first = shop.sellOnCredit(cart, shop.ani, 37'000);
        const auto second = shop.sellOnCredit(cart, shop.ani, 37'000);
        QCOMPARE(second.saleId, first.saleId);
        QCOMPARE(second.debt, 60'000);
        QCOMPARE(second.change, 0);
        QCOMPARE(debtOf(*shop.db, shop.ani), 60'000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void tekanDuaKali_satuTransaksi()
    {
        Shop shop;
        shop.seedMockItems();
        const auto cart = shop.mockCart();
        const auto first = shop.sales->finalize(cart, {PayMethod::Cash, 150000}, {125000}, shop.cashier());
        const auto second = shop.sales->finalize(cart, {PayMethod::Cash, 150000}, {125000}, shop.cashier());
        QVERIFY(first.ok() && second.ok());
        QCOMPARE(second.value().saleId, first.value().saleId);
        QCOMPARE(second.value().number, 1);
        QCOMPARE(second.value().change, 25000);
        QCOMPARE(shop.number(u"SELECT count(*) FROM sales"_s), 1);
        QCOMPARE(shop.state("mi").qty, 91000);
    }

    void hargaBerubahSaatBayar()
    {
        Shop shop;
        shop.seedMockItems();
        const auto cart = shop.mockCart();
        const auto total = shop.sales->price(cart).total;
        QVERIFY(shop.exec(u"UPDATE item_units SET price = 4000 WHERE price = 3500"_s));
        QCOMPARE(codeOf(shop.sales->finalize(cart, {PayMethod::Cash, 200000}, {total}, shop.cashier())), ErrorCode::PriceChanged);
        QCOMPARE(shop.number(u"SELECT count(*) FROM sales"_s), 0);
    }

    void hargaBaru_tidakMengubahYangLama()
    {
        Shop shop;
        shop.seedMockItems();
        shop.sell(shop.cart({{"mi", 1000}}));
        auto item = *shop.catalog->item(shop.id("mi"));
        item.units[0].price = 4000;
        item.name = u"Mi goreng baru"_s;
        QVERIFY(shop.catalog->saveItem({item.id, item.name, item.categoryId, item.kind, item.lowQty, item.units}, shop.owner()).ok());
        QVERIFY(shop.stock->receive(shop.id("mi"), shop.unit("mi"), 10000, 50000, shop.owner()).ok());
        Query q(*shop.db, u"SELECT item_name, unit_price, amount, cost FROM sale_lines"_s);
        QVERIFY(q.next());
        QCOMPARE(q.text(0), u"Mi goreng instan"_s);
        QCOMPARE(q.i64(1), 3500);
        QCOMPARE(q.i64(2), 3500);
        QCOMPARE(q.i64(3), 2950);
    }

    void diskon_batasKasir()
    {
        Shop shop;
        shop.seedMockItems();
        const auto attempt = [&](Rupiah discount, std::optional<qint64> approved, const Actor &actor) {
            auto cart = shop.cart({{"gas", 1000}});
            cart.discount = discount;
            cart.discountApprovedBy = approved;
            return codeOf(shop.sales->finalize(cart, {PayMethod::Cash, 22000}, {22000 - discount}, actor));
        };
        QCOMPARE(attempt(5000, {}, shop.cashier()), ErrorCode::Count);
        QCOMPARE(attempt(5001, {}, shop.cashier()), ErrorCode::NeedsOwner);
        QCOMPARE(attempt(5001, shop.cashierId, shop.cashier()), ErrorCode::NeedsOwner);
        QCOMPARE(attempt(5001, shop.ownerId, shop.cashier()), ErrorCode::Count);
        QCOMPARE(shop.number(u"SELECT approved_by FROM sales ORDER BY id DESC LIMIT 1"_s), shop.ownerId);
        QCOMPARE(attempt(20000, {}, shop.owner()), ErrorCode::Count);
        QCOMPARE(shop.number(u"SELECT count(approved_by) FROM sales"_s), 1);
    }

    void izinDiskon_hanyaUntukBelanjaSebesarItu()
    {
        Shop shop;
        shop.seedMockItems();
        const auto attempt = [&](Rupiah approvedFor) {
            auto cart = shop.cart({{"gas", 1000}}); // 22.000
            cart.discount = 10000;
            cart.discountApprovedBy = shop.ownerId;
            cart.discountApprovedFor = approvedFor;
            return codeOf(shop.sales->finalize(cart, {PayMethod::Cash, 12000}, {12000}, shop.cashier()));
        };
        QCOMPARE(attempt(22001), ErrorCode::NeedsOwner);
        QCOMPARE(attempt(22000), ErrorCode::Count);
    }

    void diskonLebihBesarDariBelanja()
    {
        Shop shop;
        shop.seedMockItems();
        auto cart = shop.cart({{"kerupuk", 1000}});
        cart.discount = 1001;
        QCOMPARE(codeOf(shop.sales->finalize(cart, {PayMethod::Cash, 1000}, {0}, shop.owner())), ErrorCode::DiscountTooLarge);
        cart.discount = -1;
        QCOMPARE(codeOf(shop.sales->finalize(cart, {PayMethod::Cash, 2000}, {1001}, shop.owner())), ErrorCode::DiscountTooLarge);
        cart.discount = 1000; // gratis boleh
        QCOMPARE(codeOf(shop.sales->finalize(cart, {PayMethod::Cash, 0}, {0}, shop.owner())), ErrorCode::Count);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void lewatTengahMalam_nomorMulaiLagi()
    {
        Shop shop;
        shop.seedMockItems();
        shop.clock.t = at("2026-12-23T23:59:50");
        QCOMPARE(shop.sell(shop.cart({{"mi", 1000}})).number, 1);
        QCOMPARE(shop.sell(shop.cart({{"mi", 1000}})).number, 2);
        shop.clock.t = at("2026-12-24T00:00:05");
        const auto r = shop.sell(shop.cart({{"mi", 1000}}));
        QCOMPARE(r.number, 1);
        QCOMPARE(r.day, u"2026-12-24"_s);
    }

    void jamMundur()
    {
        Shop shop;
        shop.seedMockItems();
        shop.clock.t = at("2026-12-23T12:00:00");
        shop.sell(shop.cart({{"mi", 1000}}));
        const auto attempt = [&](const Actor &actor, bool approved) {
            return codeOf(shop.sales->finalize(shop.cart({{"mi", 1000}}), {PayMethod::Cash, 3500}, {3500, approved}, actor));
        };
        shop.clock.t = at("2026-12-23T11:49:00"); // 11 menit
        QCOMPARE(attempt(shop.cashier(), false), ErrorCode::ClockBehind);
        QCOMPARE(attempt(shop.cashier(), true), ErrorCode::ClockBehind); // tanpa izin Pemilik
        QCOMPARE(attempt(shop.approvedByOwner(), true), ErrorCode::Count);
        QCOMPARE(attempt(shop.cashier(), false), ErrorCode::Count); // cukup diizinkan sekali
        shop.clock.t = at("2026-12-23T11:40:00"); // 9 menit dari transaksi terakhir
        QCOMPARE(attempt(shop.cashier(), false), ErrorCode::Count);
    }

    void diskPenuh_tidakAdaSetengahJadi()
    {
        Shop shop;
        shop.seedMockItems();
        auto cart = Cart::fresh();
        for (int i = 0; i < 200; ++i)
            cart.lines << CartLine{shop.id("beras"), shop.unit("beras"), 10};
        const auto total = shop.sales->price(cart).total;
        const auto sellBig = [&] { return shop.sales->finalize(cart, {PayMethod::Cash, total}, {total}, shop.cashier()); };

        const auto before = snapshot(shop);
        QVERIFY(shop.exec(u"PRAGMA max_page_count = 1"_s)); // file tidak bisa tumbuh, seperti disk penuh
        QCOMPARE(codeOf(sellBig()), ErrorCode::SaveFailed);
        QCOMPARE(snapshot(shop), before);
        QVERIFY(shop.exec(u"PRAGMA max_page_count = 1073741823"_s));
        QCOMPARE(codeOf(sellBig()), ErrorCode::Count); // keranjang yang sama bisa dibayar lagi
        QCOMPARE(shop.verifyAll(), QString());
    }

    void gagalDiTengah_semuaBatal()
    {
        Shop shop;
        shop.seedMockItems();
        QVERIFY(shop.exec(u"CREATE TRIGGER uji BEFORE INSERT ON payments BEGIN SELECT RAISE(ABORT, 'uji'); END"_s));
        const auto before = snapshot(shop);
        QCOMPARE(codeOf(shop.sales->finalize(shop.mockCart(), {PayMethod::Cash, 150000}, {125000}, shop.cashier())),
                 ErrorCode::SaveFailed);
        QCOMPARE(snapshot(shop), before);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void keranjangBermasalah()
    {
        Shop shop;
        shop.seedMockItems();
        const auto pay = [&](const Cart &cart) {
            return codeOf(shop.sales->finalize(cart, {PayMethod::Cash, 1'000'000}, {shop.sales->price(cart).total}, shop.cashier()));
        };
        QCOMPARE(pay(Cart::fresh()), ErrorCode::EmptyCart);
        QCOMPARE(pay(shop.cart({{"mi", 1500}})), ErrorCode::InvalidQty);
        QCOMPARE(pay(shop.cart({{"beras/karung", 1500}})), ErrorCode::InvalidQty);
        QCOMPARE(pay(shop.cart({{"mi", 0}})), ErrorCode::InvalidQty);
        QCOMPARE(pay(shop.cart({{"mi", -1000}})), ErrorCode::InvalidQty);

        const auto cart = shop.cart({{"mi", 1000}, {"teh", 1000}});
        QVERIFY(shop.catalog->setArchived(shop.id("mi"), true, shop.owner()).ok());
        QVERIFY(!shop.sales->price(cart).lines[0].available);
        QVERIFY(shop.sales->price(cart).lines[1].available);
        QCOMPARE(pay(cart), ErrorCode::ItemArchived);
        QCOMPARE(shop.number(u"SELECT count(*) FROM sales"_s), 0);
    }

    void seringDibeli_menurutTransaksi()
    {
        Shop shop;
        shop.seedMockItems();
        shop.clock.t = at("2026-11-22T10:00:00"); // 31 hari sebelumnya
        for (int i = 0; i < 5; ++i)
            shop.sell(shop.cart({{"korek", 1000}}));
        shop.clock.t = at("2026-12-23T10:00:00");
        shop.sell(shop.cart({{"beras", 1000}, {"mi", 1000}, {"telur", 1000}}));
        shop.sell(shop.cart({{"beras", 1000}, {"mi", 20000}}));
        shop.sell(shop.cart({{"beras", 1000}}));
        const auto list = shop.catalog->frequent();
        QCOMPARE(list.size(), 16);
        QCOMPARE(list[0].id, shop.id("beras"));
        QCOMPARE(list[1].id, shop.id("mi"));
        QCOMPARE(list[2].id, shop.id("telur"));
        QVERIFY(list[3].id != shop.id("korek"));
    }
};

QTEST_GUILESS_MAIN(TstSales)
#include "tst_sales.moc"
