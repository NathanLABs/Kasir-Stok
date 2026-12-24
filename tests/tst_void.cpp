#include "support.h"

#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

class TstVoid : public QObject
{
    Q_OBJECT
private slots:
    void batal_mengembalikanTepat()
    {
        Shop shop;
        shop.seedMockItems();
        const auto before = shop.allStates();
        const auto sale = shop.sell(shop.mockCart(), PayMethod::Cash, 150000);
        QVERIFY(shop.allStates() != before);

        shop.clock.t = at("2026-12-23T13:26:00");
        QVERIFY(shop.sales->voidSale(sale.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.approvedByOwner()).ok());
        QCOMPARE(shop.allStates(), before);
        QCOMPARE(shop.verifyAll(), QString());

        const auto row = shop.sales->list(u"2026-12-23"_s).first();
        QVERIFY(row.voided);
        const auto receipt = shop.sales->receipt(sale.saleId);
        QCOMPARE(receipt->voidedAt, std::optional(shop.clock.now()));
        QCOMPARE(receipt->voidedBy, u"Rina"_s);
        QCOMPARE(receipt->voidAllowedBy, u"Bu Siti"_s);
        QCOMPARE(receipt->voidReason, std::optional(VoidReason::WrongItem));
        const auto move = shop.stock->history({shop.id("mi")}).first();
        QCOMPARE(move.kind, MoveKind::Void);
        QCOMPARE(move.qty, 5000);
        QCOMPARE(move.saleNumber, std::optional(1));
    }

    void batal_setelahBarangMasukLagi()
    {
        Shop shop;
        shop.seedMockItems();
        const auto before = shop.state("mi");
        const auto sale = shop.sell(shop.cart({{"mi", 96000}})); // sampai habis
        QVERIFY(shop.stock->receive(shop.id("mi"), shop.unit("mi", u"dus"_s), 1000, 200000, shop.owner()).ok());
        QVERIFY(shop.sales->voidSale(sale.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner()).ok());
        QCOMPARE(shop.state("mi").qty, before.qty + 40000);
        QCOMPARE(shop.state("mi").value, before.value + 200000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void batal_barangArsipTetapKembali()
    {
        Shop shop;
        shop.seedMockItems();
        const auto sale = shop.sell(shop.cart({{"mi", 1000}}));
        QVERIFY(shop.catalog->setArchived(shop.id("mi"), true, shop.owner()).ok());
        QVERIFY(shop.sales->voidSale(sale.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner()).ok());
        QCOMPARE(shop.state("mi").qty, 96000);
    }

    void batalDuaKali()
    {
        Shop shop;
        shop.seedMockItems();
        const auto sale = shop.sell(shop.mockCart());
        const auto attempt = [&] {
            return shop.sales->voidSale(sale.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner());
        };
        QVERIFY(attempt().ok());
        const auto states = shop.allStates();
        QCOMPARE(attempt().error().code, ErrorCode::AlreadyVoided);
        QCOMPARE(shop.allStates(), states);
    }

    void batal_perluPemilik()
    {
        Shop shop;
        shop.seedMockItems();
        const auto sale = shop.sell(shop.mockCart());
        QCOMPARE(shop.sales->voidSale(sale.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.cashier()).error().code,
                 ErrorCode::NeedsOwner);
        QVERIFY(shop.sales->voidSale(sale.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.approvedByOwner()).ok());
        QCOMPARE(shop.number(u"SELECT user_id FROM voids"_s), shop.cashierId);
        QCOMPARE(shop.number(u"SELECT approved_by FROM voids"_s), shop.ownerId);
    }

    void batal_alasanLainPerluCatatan()
    {
        Shop shop;
        shop.seedMockItems();
        const auto sale = shop.sell(shop.mockCart());
        const auto attempt = [&](const QString &note) {
            return shop.sales->voidSale(sale.saleId, VoidReason::Other, note, PayMethod::Cash, shop.owner());
        };
        QCOMPARE(attempt(u"  "_s).error().code, ErrorCode::NoteRequired);
        QVERIFY(attempt(u"Uji coba"_s).ok());
        QCOMPARE(shop.sales->receipt(sale.saleId)->voidNote, u"Uji coba"_s);
    }

    void batal_caraUangKembali()
    {
        Shop shop;
        shop.seedMockItems();
        const auto refund = [&](PayMethod paid, PayMethod back) {
            const auto sale = shop.sell(shop.cart({{"mi", 1000}}), paid);
            const auto r = shop.sales->voidSale(sale.saleId, VoidReason::WrongItem, {}, back, shop.owner());
            return r.ok() ? ErrorCode::Count : r.error().code;
        };
        QCOMPARE(refund(PayMethod::Cash, PayMethod::Cash), ErrorCode::Count);
        QCOMPARE(refund(PayMethod::Cash, PayMethod::Transfer), ErrorCode::InvalidRefund);
        QCOMPARE(refund(PayMethod::Qris, PayMethod::Cash), ErrorCode::Count);
        QCOMPARE(refund(PayMethod::Transfer, PayMethod::Transfer), ErrorCode::Count);
        QCOMPARE(refund(PayMethod::Qris, PayMethod::Qris), ErrorCode::InvalidRefund);
        QCOMPARE(shop.number(u"SELECT count(*) FROM voids"_s), 3);
    }

    void transaksiTidakAda()
    {
        Shop shop;
        QVERIFY(!shop.sales->voidSale(999, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner()).ok());
        QVERIFY(!shop.sales->receipt(999));
    }

    void nomorBatal_tidakDipakaiUlang()
    {
        Shop shop;
        shop.seedMockItems();
        const auto first = shop.sell(shop.cart({{"mi", 1000}}));
        QVERIFY(shop.sales->voidSale(first.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner()).ok());
        QCOMPARE(shop.sell(shop.cart({{"mi", 1000}})).number, 2);
    }

    void batal_tidakDihitungSeringDibeli()
    {
        Shop shop;
        shop.seedMockItems();
        for (int i = 0; i < 3; ++i) {
            const auto sale = shop.sell(shop.cart({{"korek", 1000}}));
            QVERIFY(shop.sales->voidSale(sale.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner()).ok());
        }
        shop.sell(shop.cart({{"mi", 1000}}));
        QCOMPARE(shop.catalog->frequent().first().id, shop.id("mi"));
    }

    void daftar_urutDanCari()
    {
        Shop shop;
        shop.seedMockItems();
        shop.sell(shop.cart({{"mi", 1000}, {"telur", 500}}));
        shop.clock.t = shop.clock.t.addSecs(60);
        shop.sell(shop.cart({{"gas", 1000}}), PayMethod::Qris);
        shop.clock.t = shop.clock.t.addDays(1);
        shop.sell(shop.cart({{"mi", 1000}}));

        const auto today = shop.sales->list(u"2026-12-23"_s);
        QCOMPARE(today.size(), 2);
        QCOMPARE(today[0].number, 2); // terbaru dulu
        QCOMPARE(today[0].method, PayMethod::Qris);
        QCOMPARE(today[0].total, 22000);
        QCOMPARE(today[0].voided, false);
        QCOMPARE(today[1].items, u"Mi goreng instan, Telur ayam"_s);
        const auto numbers = [&](const QString &text) {
            QList<int> list;
            for (const auto &row : shop.sales->list(u"2026-12-23"_s, text))
                list << row.number;
            return list;
        };
        QCOMPARE(numbers(u"0002"_s), QList<int>{2});
        QCOMPARE(numbers(u"2"_s), QList<int>{2});
        QCOMPARE(numbers(u"000"_s), (QList<int>{2, 1})); // nomornya belum selesai diketik
        QCOMPARE(numbers(u"0003"_s), QList<int>());
        QCOMPARE(numbers(u"TELUR"_s), QList<int>{1});
        QCOMPARE(numbers(u"%"_s), QList<int>());
        QCOMPARE(numbers(u"  "_s).size(), 2);
        QCOMPARE(shop.sales->list(u"2026-12-24"_s).size(), 1);
    }

    void struk_isinyaLengkap()
    {
        Shop shop;
        shop.seedMockItems();
        QVERIFY(shop.settings->setShop({u"Toko Berkah"_s, u"Jl. Melati No. 8"_s, u"0812"_s, u"Terima kasih"_s}).ok());
        QVERIFY(shop.settings->setAsset(AssetKey::Logo, "gambar").ok());
        const auto sale = shop.sell(shop.mockCart(), PayMethod::Cash, 150000);
        const auto r = shop.sales->receipt(sale.saleId);
        QVERIFY(r);
        QCOMPARE(r->shop.name, u"Toko Berkah"_s);
        QCOMPARE(r->logo, QByteArray("gambar"));
        QCOMPARE(r->number, 1);
        QCOMPARE(r->at, shop.clock.now());
        QCOMPARE(r->cashier, u"Rina"_s);
        QCOMPARE(r->lines.size(), 7);
        QCOMPARE(r->lines[1].name, u"Telur ayam"_s);
        QCOMPARE(r->lines[1].qty, 500);
        QCOMPARE(r->lines[1].unit, u"kg"_s);
        QCOMPARE(r->lines[1].unitPrice, 30000);
        QCOMPARE(r->lines[1].amount, 15000);
        QCOMPARE(r->subtotal, 127000);
        QCOMPARE(r->discount, 2000);
        QCOMPARE(r->total, 125000);
        QCOMPARE(r->method, PayMethod::Cash);
        QCOMPARE(r->tendered, 150000);
        QCOMPARE(r->change, 25000);
        QCOMPARE(r->copy, false);
        QVERIFY(!r->voidedAt);
    }

    void omzetHari_tanpaYangBatal()
    {
        Shop shop;
        shop.seedMockItems();
        shop.sell(shop.cart({{"mi", 1000}}));
        const auto sale = shop.sell(shop.cart({{"gas", 1000}}));
        QVERIFY(shop.sales->voidSale(sale.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner()).ok());
        const auto sum = shop.sales->daySummary(u"2026-12-23"_s);
        QCOMPARE(sum.count, 1);
        QCOMPARE(sum.total, 3500);
        QCOMPARE(sum.voided, 1);
    }
};

QTEST_GUILESS_MAIN(TstVoid)
#include "tst_void.moc"
