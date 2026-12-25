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

        QList<qint64> people;
        for (const auto &name : {u"Bu Ani"_s, u"Pak Budi"_s, u"Mbak Rini"_s, u"Zaki"_s, u"Bu Tuti"_s})
            people << shop.customers->save({0, name}, shop.cashier()).value();
        const auto person = [&] { return people[random.bounded(people.size())]; };
        const auto someone = [&] { return random.bounded(2) ? shop.owner() : shop.cashier(); };

        QHash<int, int> outcomes; // kode kesalahan -> berapa kali
        QList<Cart> waiting;
        int sold = 0, voided = 0, credit = 0, returned = 0, installments = 0, corrected = 0, closed = 0;
        for (int step = 1; step <= 3000; ++step) {
            shop.clock.t = shop.clock.t.addSecs(random.bounded(1, 400));
            const auto item = *shop.catalog->item(pick());
            const auto &unit = item.units[random.bounded(item.units.size())];
            const int dice = random.bounded(100);
            std::optional<Error> error;
            if (dice < 10) {
                const auto r = shop.stock->receive(item.id, unit.id, amount(item, unit), random.bounded(0, 400000), shop.owner());
                if (!r.ok())
                    error = r.error();
            } else if (dice < 15) {
                const bool whole = item.kind == SellKind::Count;
                const Milli actual = whole ? random.bounded(0, 60) * 1000 : random.bounded(0, 30000);
                const auto r = shop.stock->correctTo(item.id, actual, CorrectionReason(random.bounded(5)), {}, {}, shop.owner());
                if (!r.ok())
                    error = r.error();
            } else if (dice < 52) {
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
                const auto method = PayMethod(random.bounded(4));
                const bool owed = method == PayMethod::Debt;
                const PaymentInput payment = owed ? PaymentInput{method, random.bounded(2) ? random.bounded(qint64(0), total + total / 4 + 500) : 0, person()}
                                                  : PaymentInput{method, total + random.bounded(-200, 50000)};
                const auto r = shop.sales->finalize(cart, payment, {total}, someone());
                if (r.ok()) {
                    ++sold;
                    credit += owed;
                } else {
                    error = r.error();
                }
            } else if (dice < 60) {
                const auto last = shop.number(u"SELECT coalesce(max(id), 0) FROM sales"_s);
                if (last > 0) {
                    const auto r = shop.sales->voidSale(random.bounded(last) + 1, VoidReason(random.bounded(3)), {},
                                                        random.bounded(2) ? PayMethod::Cash : PayMethod::Transfer, shop.owner());
                    if (r.ok())
                        ++voided;
                    else
                        error = r.error();
                }
            } else if (dice < 72) {
                // Sebagian barang dari transaksi mana pun, kadang lebih banyak dari yang masih bisa diretur.
                const auto last = shop.number(u"SELECT coalesce(max(id), 0) FROM sales"_s);
                if (last > 0) {
                    ReturnInput in{random.bounded(last) + 1, {}, ReturnReason(random.bounded(4)), u"x"_s,
                                   random.bounded(3) ? PayMethod::Cash : PayMethod::Transfer};
                    for (const auto &line : shop.returns->lines(in.saleId)) {
                        const Milli left = line.baseQty - line.returnedQty;
                        const Milli smallest = line.kind == SellKind::Count ? 1000 : 1;
                        const int choice = random.bounded(4);
                        in.lines << ReturnLine{line.saleLineId, choice == 0 ? 0 : choice == 1 ? left : random.bounded(left / smallest + 2) * smallest};
                    }
                    const auto expected = shop.returns->preview(in);
                    const auto r = shop.returns->save(in, random.bounded(8) ? shop.approvedByOwner() : shop.cashier());
                    if (r.ok()) {
                        ++returned;
                        QCOMPARE(expected.value(), r.value());
                    } else {
                        error = r.error();
                    }
                }
            } else if (dice < 81) {
                const auto who = person();
                const auto debt = debtOf(*shop.db, who);
                const Rupiah part = random.bounded(3) == 0 ? debt : random.bounded(qint64(0), debt + debt / 10 + 2);
                const auto r = shop.customers->payInstallment(who, part, PayMethod(random.bounded(3)), someone());
                if (r.ok())
                    ++installments;
                else
                    error = r.error();
            } else if (dice < 84) {
                const Rupiah actual = random.bounded(3) == 0 ? 0 : random.bounded(qint64(0), qint64(300000));
                const auto r = shop.customers->correctDebt(person(), actual, u"x"_s, random.bounded(5) ? shop.owner() : shop.cashier());
                if (r.ok())
                    ++corrected;
                else
                    error = r.error();
            } else if (dice < 89) {
                const auto r = shop.shifts->addCash(random.bounded(2) ? CashKind::In : CashKind::Out, random.bounded(0, 50000), u"x"_s, someone());
                if (!r.ok())
                    error = r.error();
            } else if (dice < 94) {
                // Tutup kasir yang sedang buka, kadang dengan penjualan di antara hitungan dan penutupannya.
                const auto count = shop.shifts->count(random.bounded(0, 500000), someone());
                if (count.ok()) {
                    if (random.bounded(4) == 0)
                        (void)shop.shifts->addCash(CashKind::In, 500, u"x"_s, someone());
                    const auto r = shop.shifts->close(random.bounded(0, 500000), count.value().expected, {}, someone());
                    if (r.ok())
                        ++closed;
                    else
                        error = r.error();
                } else {
                    error = count.error();
                    if (random.bounded(4)) // kadang berjualan dulu tanpa kasir buka
                        QVERIFY(shop.shifts->open(random.bounded(0, 300000), someone()).ok());
                }
                shop.clock.t = shop.clock.t.addSecs(random.bounded(1, 30000)); // kadang sudah berganti hari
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
        const auto played = u"%1 terjual, %2 batal, %3 kasbon, %4 retur, %5 cicilan, %6 koreksi kasbon, %7 tutup kasir"_s.arg(sold).arg(voided)
                                .arg(credit).arg(returned).arg(installments).arg(corrected).arg(closed);
        qInfo().noquote() << played;
        QVERIFY2(sold > 200 && voided > 50 && credit >= 50 && returned >= 50 && installments >= 30 && corrected >= 20 && closed >= 10, qPrintable(played));
        for (const auto code : {ErrorCode::OutOfStock, ErrorCode::NeedsOwner, ErrorCode::AlreadyVoided, ErrorCode::HasReturns,
                                ErrorCode::ReturnTooMuch, ErrorCode::InstallmentTooHigh, ErrorCode::NothingOwed, ErrorCode::ShiftNotOpen,
                                ErrorCode::ShiftChanged}) // penolakan juga ikut teruji
            QVERIFY2(outcomes.value(int(code)) > 0, qPrintable(errorText({code})));

        shop.reopenDb();
        QCOMPARE(shop.verifyAll(), QString());
    }
};

QTEST_GUILESS_MAIN(TstInvariants)
#include "tst_invariants.moc"
