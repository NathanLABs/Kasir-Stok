#include "support.h"

#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

class TstDrafts : public QObject
{
    Q_OBJECT
private slots:
    void keranjangMunculLagi_setelahDibukaUlang()
    {
        Shop shop;
        shop.seedMockItems();
        QVERIFY(!shop.drafts->loadActive());
        auto cart = shop.mockCart();
        cart.discount = 9000;
        cart.discountApprovedBy = shop.ownerId;
        cart.discountApprovedFor = 100'000;
        cart.label = u"Bu \"Ani\" & Co"_s;
        QVERIFY(shop.drafts->saveActive(cart).ok());
        cart.lines.removeLast();
        QVERIFY(shop.drafts->saveActive(cart).ok());
        shop.reopenDb();
        QCOMPARE(shop.drafts->loadActive(), std::optional(cart));
        QCOMPARE(shop.number(u"SELECT count(*) FROM drafts"_s), 1);
        QVERIFY(shop.drafts->clearActive().ok());
        QVERIFY(!shop.drafts->loadActive());
    }

    void keranjangBaru_menggantikanYangAktif()
    {
        Shop shop;
        shop.seedMockItems();
        QVERIFY(shop.drafts->saveActive(shop.mockCart()).ok());
        const auto next = shop.cart({{"mi", 1000}});
        QVERIFY(shop.drafts->saveActive(next).ok());
        QCOMPARE(shop.drafts->loadActive(), std::optional(next));
        QCOMPARE(shop.number(u"SELECT count(*) FROM drafts"_s), 1);
    }

    void tahanDanBukaLagi()
    {
        Shop shop;
        shop.seedMockItems();
        const auto cart = shop.mockCart();
        QVERIFY(shop.drafts->saveActive(cart).ok());
        QVERIFY(shop.drafts->hold(cart, u"  Bu Ani "_s).ok());
        QVERIFY(!shop.drafts->loadActive());
        auto held = shop.drafts->held();
        QCOMPARE(held.size(), 1);
        QCOMPARE(held[0].cart.label, u"Bu Ani"_s);
        QCOMPARE(held[0].at, shop.clock.now());

        const auto back = shop.drafts->resume(cart.token);
        QVERIFY(back);
        QCOMPARE(back->lines, cart.lines);
        QCOMPARE(back->token, cart.token);
        QCOMPARE(back->discount, 2000);
        QVERIFY(shop.drafts->held().isEmpty());
        QCOMPARE(shop.drafts->loadActive(), back); // langsung menjadi keranjang aktif
        QVERIFY(!shop.drafts->resume(u"tidak-ada"_s));
    }

    void tahanDua_urutTerbaruDulu()
    {
        Shop shop;
        shop.seedMockItems();
        QVERIFY(shop.drafts->hold(shop.cart({{"mi", 1000}}), u"Satu"_s).ok());
        shop.clock.t = shop.clock.t.addSecs(60);
        QVERIFY(shop.drafts->hold(shop.cart({{"teh", 1000}}), {}).ok());
        const auto held = shop.drafts->held();
        QCOMPARE(held.size(), 2);
        QCOMPARE(held[0].cart.label, QString());
        QCOMPARE(held[1].cart.label, u"Satu"_s);
        QVERIFY(shop.drafts->discard(held[0].cart.token).ok());
        QCOMPARE(shop.drafts->held().size(), 1);
    }

    void bukaYangDitahan_keranjangAktifTidakHilang()
    {
        Shop shop;
        shop.seedMockItems();
        const auto waiting = shop.cart({{"mi", 1000}});
        const auto current = shop.cart({{"teh", 1000}});
        QVERIFY(shop.drafts->hold(waiting, u"Bu Ani"_s).ok());
        QVERIFY(shop.drafts->saveActive(current).ok());
        QVERIFY(shop.drafts->resume(waiting.token));
        QCOMPARE(shop.drafts->loadActive()->token, waiting.token);
        const auto held = shop.drafts->held();
        QCOMPARE(held.size(), 1); // yang tadi aktif bertukar menjadi ditahan
        QCOMPARE(held[0].cart.token, current.token);
    }

    void setelahDibayar_drafHilang()
    {
        Shop shop;
        shop.seedMockItems();
        const auto cart = shop.mockCart();
        QVERIFY(shop.drafts->saveActive(cart).ok());
        shop.sell(cart);
        QVERIFY(!shop.drafts->loadActive());
        QCOMPARE(shop.number(u"SELECT count(*) FROM drafts"_s), 0);
    }

    void isiRusak_tidakMembuatMacet()
    {
        Shop shop;
        shop.seedMockItems();
        for (const auto &payload : {u"{oops"_s, u"[]"_s, u"{\"v\":99}"_s, u"{\"v\":1,\"lines\":[{\"item\":\"x\"}]}"_s, u""_s}) {
            QVERIFY(Query(*shop.db, u"INSERT INTO drafts(token, held, payload, updated_at) VALUES ('a', 0, ?, 0)"_s, {payload}).ok());
            QVERIFY2(!shop.drafts->loadActive(), qPrintable(payload));
            QCOMPARE(shop.number(u"SELECT count(*) FROM drafts"_s), 0); // dibuang, tidak mengganggu lagi
        }
        QVERIFY(Query(*shop.db, u"INSERT INTO drafts(token, held, payload, updated_at) VALUES ('b', 1, '{', 0)"_s).ok());
        QVERIFY(shop.drafts->held().isEmpty());
        QVERIFY(shop.drafts->saveActive(shop.mockCart()).ok());
    }

    void barangBerubah_ditandai()
    {
        Shop shop;
        shop.seedMockItems();
        const auto cart = shop.cart({{"mi", 50000}, {"teh", 1000}});
        QVERIFY(shop.drafts->hold(cart, {}).ok());
        shop.sell(shop.cart({{"mi", 60000}}));
        QVERIFY(shop.catalog->setArchived(shop.id("teh"), true, shop.owner()).ok());
        const auto priced = shop.sales->price(*shop.drafts->resume(cart.token));
        QCOMPARE(priced.lines[0].enoughStock, false);
        QCOMPARE(priced.lines[0].available, true);
        QCOMPARE(priced.lines[1].available, false);
    }

    void hargaTerbaru_saatDibukaLagi()
    {
        Shop shop;
        shop.seedMockItems();
        const auto cart = shop.cart({{"mi", 1000}});
        QVERIFY(shop.drafts->hold(cart, {}).ok());
        QVERIFY(shop.exec(u"UPDATE item_units SET price = 4000 WHERE price = 3500"_s));
        QCOMPARE(shop.sales->price(*shop.drafts->resume(cart.token)).total, 4000);
    }
};

QTEST_GUILESS_MAIN(TstDrafts)
#include "tst_drafts.moc"
