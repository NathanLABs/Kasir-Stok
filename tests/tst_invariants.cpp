// Ribuan tindakan acak, lalu semua angka harus tetap saling cocok.
#include "support.h"

#include <QRandomGenerator>
#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

class TstInvariants : public QObject
{
    Q_OBJECT
private slots:
    void tindakanAcak_data()
    {
        QTest::addColumn<uint>("seed");
        for (const uint seed : {20261223u, 1u, 2u, 3u, 4u})
            QTest::newRow(qPrintable(QString::number(seed))) << seed;
    }

    void tindakanAcak()
    {
        QFETCH(uint, seed);
        QRandomGenerator random(seed);
        Shop shop;
        QVERIFY(shop.exec(u"PRAGMA synchronous = OFF"_s)); // yang diuji angkanya, bukan ketahanan disk
        shop.seedMockItems();
        const auto keys = [&] {
            auto list = shop.ids.keys();
            list.sort();
            return list;
        }();
        const auto pick = [&] { return shop.ids.value(keys[random.bounded(keys.size())]); };
        const auto amount = [&](const Item &item, const ItemUnit &unit) -> Milli {
            const bool whole = item.kind == SellKind::Count || !unit.isBase;
            return whole ? random.bounded(1, 9) * 1000 : random.bounded(1, 4000);
        };

        QHash<int, int> outcomes; // kode kesalahan -> berapa kali
        QList<Cart> waiting;
        int sold = 0, voided = 0;
        for (int step = 1; step <= 2000; ++step) {
            shop.clock.t = shop.clock.t.addSecs(random.bounded(1, 400));
            const auto item = *shop.catalog->item(pick());
            const auto &unit = item.units[random.bounded(item.units.size())];
            const int dice = random.bounded(100);
            std::optional<Error> error;
            if (dice < 14) {
                const auto r = shop.stock->receive(item.id, unit.id, amount(item, unit), random.bounded(0, 400000), shop.owner());
                if (!r.ok())
                    error = r.error();
            } else if (dice < 22) {
                const bool whole = item.kind == SellKind::Count;
                const Milli actual = whole ? random.bounded(0, 60) * 1000 : random.bounded(0, 30000);
                const auto r = shop.stock->correctTo(item.id, actual, CorrectionReason(random.bounded(5)), {}, {}, shop.owner());
                if (!r.ok())
                    error = r.error();
            } else if (dice < 80) {
                Cart cart = !waiting.isEmpty() && random.bounded(4) == 0 ? waiting.takeFirst() : Cart::fresh();
                for (int i = random.bounded(1, 7); i > 0; --i) {
                    const auto other = *shop.catalog->item(pick());
                    const auto &u = other.units[random.bounded(other.units.size())];
                    cart.lines << CartLine{other.id, u.id, amount(other, u)};
                }
                const auto subtotal = shop.sales->price(cart).subtotal;
                if (random.bounded(3) == 0)
                    cart.discount = random.bounded(qint64(0), subtotal + 2);
                if (random.bounded(10) == 0) {
                    QVERIFY(shop.drafts->hold(cart, u"x"_s).ok());
                    waiting << cart;
                    continue;
                }
                const auto total = shop.sales->price(cart).total;
                const auto method = PayMethod(random.bounded(3));
                const auto r = shop.sales->finalize(cart, {method, total + random.bounded(-200, 50000)}, {total},
                                                    random.bounded(2) ? shop.owner() : shop.cashier());
                if (r.ok())
                    ++sold;
                else
                    error = r.error();
            } else if (dice < 94) {
                const auto last = shop.number(u"SELECT coalesce(max(id), 0) FROM sales"_s);
                if (last > 0) {
                    const auto r = shop.sales->voidSale(random.bounded(last) + 1, VoidReason(random.bounded(3)), {},
                                                        random.bounded(2) ? PayMethod::Cash : PayMethod::Transfer, shop.owner());
                    if (r.ok())
                        ++voided;
                    else
                        error = r.error();
                }
            } else {
                ItemDraft draft{item.id, item.name, item.categoryId, item.kind, item.lowQty, item.units};
                draft.units[0].price = random.bounded(1, 60000);
                const auto r = shop.catalog->saveItem(draft, shop.owner());
                if (!r.ok())
                    error = r.error();
            }
            if (error) {
                ++outcomes[int(error->code)];
                QVERIFY2(error->code != ErrorCode::SaveFailed, qPrintable(u"langkah %1: %2"_s.arg(step).arg(error->detail)));
            }
            if (step % 100 == 0)
                QVERIFY2(shop.verifyAll().isEmpty(), qPrintable(u"langkah %1: %2"_s.arg(step).arg(shop.verifyAll())));
        }
        QVERIFY2(sold > 200 && voided > 50, qPrintable(u"%1 terjual, %2 batal"_s.arg(sold).arg(voided)));
        QVERIFY(outcomes.value(int(ErrorCode::OutOfStock)) > 0); // penolakan juga ikut teruji
        QVERIFY(outcomes.value(int(ErrorCode::NeedsOwner)) > 0);
        QVERIFY(outcomes.value(int(ErrorCode::AlreadyVoided)) > 0);

        shop.reopenDb();
        QCOMPARE(shop.verifyAll(), QString());
    }
};

QTEST_GUILESS_MAIN(TstInvariants)
#include "tst_invariants.moc"
