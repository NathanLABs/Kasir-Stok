#include "support.h"

#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

ErrorCode codeOf(const auto &result)
{
    return result.ok() ? ErrorCode::Count : result.error().code;
}

struct Counter : CreditShop
{
    qint64 line(qint64 saleId, const char *key) const
    {
        return number(u"SELECT id FROM sale_lines WHERE sale_id = %1 AND item_id = %2"_s.arg(saleId).arg(id(key)));
    }
    ReturnInput input(qint64 saleId, std::initializer_list<std::pair<const char *, Milli>> lines, ReturnReason reason = ReturnReason::WrongItem,
                      PayMethod refund = PayMethod::Cash) const
    {
        ReturnInput in{saleId, {}, reason, {}, refund};
        for (const auto &[key, qty] : lines)
            in.lines << ReturnLine{line(saleId, key), qty};
        return in;
    }
    Refund give(const ReturnInput &in)
    {
        const auto preview = returns->preview(in);
        const auto saved = returns->save(in, approvedByOwner());
        if (!preview.ok() || !saved.ok())
            qFatal("Retur contoh gagal: %s", saved.ok() ? "pratinjau" : qPrintable(errorText(saved.error()) + saved.error().detail));
        if (preview.value() != saved.value())
            qFatal("Pratinjau retur berbeda dari yang disimpan");
        return saved.value();
    }
    qint64 rows(const QString &table) const { return number(u"SELECT count(*) FROM "_s + table); }
};

} // namespace

class TstReturns : public QObject
{
    Q_OBJECT
private slots:
    void bertahap_jumlahnyaTepat()
    {
        Counter shop;
        const auto sale = shop.sell(shop.mockCart(), PayMethod::Cash, 150'000).saleId;
        QCOMPARE(shop.state("mi").qty, 91'000);
        QCOMPARE(shop.give(shop.input(sale, {{"mi", 2000}})), (Refund{0, 0, 6890, 0}));
        QCOMPARE(shop.give(shop.input(sale, {{"mi", 1000}})), (Refund{0, 0, 3444, 0}));
        QCOMPARE(shop.give(shop.input(sale, {{"mi", 2000}})), (Refund{0, 0, 6890, 0}));
        QCOMPARE(shop.number(u"SELECT sum(amount) FROM return_lines"_s), 17'224);
        QCOMPARE(shop.number(u"SELECT sum(cost) FROM return_lines"_s), 14'750);
        QCOMPARE(shop.state("mi").qty, 96'000);
        QCOMPARE(shop.shifts->totals(shop.shiftId).refunds, 17'224);
        QCOMPARE(shop.verifyAll(), QString());
        QCOMPARE(codeOf(shop.returns->save(shop.input(sale, {{"mi", 1000}}), shop.owner())), ErrorCode::ReturnTooMuch);
    }

    void timbangan()
    {
        Counter shop;
        const auto sale = shop.sell(shop.mockCart(), PayMethod::Cash, 150'000).saleId;
        QCOMPARE(shop.give(shop.input(sale, {{"telur", 200}})).total(), 5906);
        QCOMPARE(shop.number(u"SELECT cost FROM return_lines"_s), 5420);
        QCOMPARE(shop.give(shop.input(sale, {{"telur", 300}})).total(), 14'764 - 5906);
        QCOMPARE(shop.state("telur").qty, 12'500);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void semuaBarang_samaDenganTotal()
    {
        Counter shop;
        const auto before = shop.allStates();
        const auto sale = shop.sell(shop.mockCart(), PayMethod::Qris).saleId;
        const auto refund = shop.give(shop.input(sale, {{"mi", 5000}, {"telur", 500}, {"beras", 2000}, {"minyak", 1000}, {"gula", 1000}, {"kopi", 1000}, {"teh", 2000}},
                                                 ReturnReason::ChangedMind, PayMethod::Transfer));
        QCOMPARE(refund, (Refund{0, 0, 0, 125'000}));
        QCOMPARE(shop.allStates(), before);
        QCOMPARE(shop.rows(u"cash_moves"_s), 0);
        QCOMPARE(shop.sales->list(u"2026-12-23"_s).first().returned, 125'000);
        for (const auto &line : shop.returns->lines(sale))
            QCOMPARE(line.returnedQty, line.baseQty);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void dus_dikembalikanPerPcs()
    {
        Counter shop;
        const auto sale = shop.sell(shop.cart({{"mi/dus", 1000}})).saleId;
        const auto lines = shop.returns->lines(sale);
        QCOMPARE(lines.size(), 1);
        QCOMPARE(lines.first().itemName, u"Mi goreng instan"_s);
        QCOMPARE(lines.first().soldAs, u"1 dus"_s);
        QCOMPARE(lines.first().baseUnit, u"pcs"_s);
        QCOMPARE(lines.first().baseQty, 40'000);
        QCOMPARE(lines.first().net, 128'000);
        QCOMPARE(shop.give(shop.input(sale, {{"mi", 5000}})).total(), 16'000);
        QCOMPARE(shop.number(u"SELECT cost FROM return_lines"_s), 14'750);
        QCOMPARE(shop.returns->lines(sale).first().returnedQty, 5000);
        QCOMPARE(shop.returns->lines(sale).first().returnedAmount, 16'000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void terlaluBanyak()
    {
        Counter shop;
        const auto sale = shop.sell(shop.mockCart(), PayMethod::Cash, 150'000).saleId;
        const auto six = shop.returns->save(shop.input(sale, {{"mi", 6000}}), shop.owner());
        QCOMPARE(codeOf(six), ErrorCode::ReturnTooMuch);
        QCOMPARE(six.error().args, (QStringList{u"Mi goreng instan"_s, u"5 pcs"_s}));
        shop.give(shop.input(sale, {{"mi", 2000}}));
        QCOMPARE(shop.returns->preview(shop.input(sale, {{"mi", 4000}})).error().args, (QStringList{u"Mi goreng instan"_s, u"3 pcs"_s}));
        QCOMPARE(codeOf(shop.returns->save(shop.input(sale, {{"mi", 2000}, {"mi", 2000}}), shop.owner())), ErrorCode::ReturnTooMuch);
        QCOMPARE(shop.rows(u"returns"_s), 1);
    }

    void isianSalah()
    {
        Counter shop;
        const auto sale = shop.sell(shop.mockCart(), PayMethod::Cash, 150'000).saleId;
        const auto other = shop.sell(shop.cart({{"kopi", 1000}})).saleId;
        const auto code = [&](const ReturnInput &in) { return codeOf(shop.returns->save(in, shop.owner())); };
        QCOMPARE(code(shop.input(sale, {})), ErrorCode::NothingToReturn);
        QCOMPARE(code(shop.input(sale, {{"mi", 0}, {"telur", 0}})), ErrorCode::NothingToReturn);
        QCOMPARE(code(shop.input(sale, {{"mi", 500}})), ErrorCode::InvalidQty);
        QCOMPARE(code(shop.input(sale, {{"mi", -1000}})), ErrorCode::InvalidQty);
        QCOMPARE(code(ReturnInput{sale, {{shop.line(other, "kopi"), 1000}}, ReturnReason::WrongItem}), ErrorCode::SaveFailed);
        QCOMPARE(code(ReturnInput{999, {{1, 1000}}, ReturnReason::WrongItem}), ErrorCode::SaveFailed);
        QCOMPARE(code(shop.input(sale, {{"mi", 1000}}, ReturnReason::Other)), ErrorCode::NoteRequired);
        auto noted = shop.input(sale, {{"mi", 1000}}, ReturnReason::Other);
        noted.note = u" Bungkusnya  sobek "_s;
        QCOMPARE(code(noted), ErrorCode::Count);
        QCOMPARE(shop.sales->receipt(sale)->returns.first().note, u"Bungkusnya sobek"_s);
        QCOMPARE(shop.rows(u"returns"_s), 1);
    }

    void rusak_modalSisanyaTetap()
    {
        Counter shop;
        const auto old = shop.sell(shop.cart({{"mi", 10'000}})).saleId;
        shop.sell(shop.cart({{"mi", 86'000}}));
        const auto soldOut = shop.state("mi");
        QCOMPARE(soldOut.qty, 0);
        shop.give(shop.input(old, {{"mi", 1000}}, ReturnReason::Damaged));
        QCOMPARE(shop.state("mi"), soldOut);

        QVERIFY(shop.stock->receive(shop.id("mi"), shop.unit("mi"), 1000, 6000, shop.owner()).ok());
        const auto before = shop.state("mi");
        QCOMPARE(before.value, 6000);
        shop.give(shop.input(old, {{"mi", 9000}}, ReturnReason::Damaged));
        QCOMPARE(shop.state("mi"), before);
        QCOMPARE(shop.stock->history({shop.id("mi")})[0].value, -9 * 2950);

        const auto recent = shop.sell(shop.cart({{"mi", 1000}})).saleId;
        const auto empty = shop.state("mi");
        QCOMPARE(empty.lastUnitCost, 6000);
        QVERIFY(shop.stock->receive(shop.id("mi"), shop.unit("mi"), 1000, 2000, shop.owner()).ok());
        shop.sell(shop.cart({{"mi", 1000}}));
        const auto cheap = shop.state("mi");
        shop.give(shop.input(recent, {{"mi", 1000}}, ReturnReason::Damaged));
        QCOMPARE(shop.state("mi"), cheap);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void rusak_langsungKeluarLagi()
    {
        Counter shop;
        const auto sale = shop.sell(shop.cart({{"mi", 5000}})).saleId;
        const auto before = shop.state("mi");
        QCOMPARE(shop.give(shop.input(sale, {{"mi", 2000}}, ReturnReason::Damaged)).cash, 7000);
        QCOMPARE(shop.state("mi"), before);
        const auto moves = shop.stock->history({shop.id("mi")});
        QCOMPARE(moves[0].kind, MoveKind::Correction);
        QCOMPARE(moves[0].qty, -2000);
        QCOMPARE(moves[0].reason, std::optional(CorrectionReason::Damaged));
        QCOMPARE(moves[0].approvedByName, u"Bu Siti"_s);
        QCOMPARE(moves[1].kind, MoveKind::Return);
        QCOMPARE(moves[1].qty, 2000);
        QCOMPARE(moves[1].saleNumber, std::optional(1));
        QCOMPARE(shop.verifyAll(), QString());

        const auto last = shop.sell(shop.cart({{"mi", 91'000}})).saleId;
        QVERIFY(shop.stock->receive(shop.id("mi"), shop.unit("mi"), 10'000, 50'000, shop.owner()).ok());
        shop.give(shop.input(last, {{"mi", 1000}}, ReturnReason::Damaged));
        QCOMPARE(shop.state("mi").qty, 10'000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void kasbon_dipotongDulu()
    {
        Counter shop;
        const auto sale = shop.sellOnCredit(shop.groceries(), shop.ani, 37'000).saleId;
        QCOMPARE(shop.give(shop.input(sale, {{"beras", 5000}})), (Refund{60'000, 0, 15'000, 0}));
        QCOMPARE(debtOf(*shop.db, shop.ani), 0);
        QCOMPARE(shop.verifyAll(), QString());
        QCOMPARE(shop.give(shop.input(sale, {{"minyak", 1000}})), (Refund{0, 0, 22'000, 0}));
        QCOMPARE(shop.shifts->totals(shop.shiftId).refunds, 37'000);
        QCOMPARE(shop.shifts->totals(shop.shiftId).expected(), 0);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void kasbon_sudahDicicil()
    {
        Counter shop;
        const auto sale = shop.sellOnCredit(shop.groceries(), shop.ani, 37'000).saleId;
        QVERIFY(shop.customers->payInstallment(shop.ani, 25'000, PayMethod::Cash, shop.cashier()).ok());
        QCOMPARE(shop.give(shop.input(sale, {{"beras", 5000}})), (Refund{35'000, 0, 40'000, 0}));
        QCOMPARE(shop.sales->receipt(sale)->returns.first().given, (MoneyBack{40'000, 0}));
        QCOMPARE(debtOf(*shop.db, shop.ani), 0);
        QCOMPARE(shop.verifyAll(), QString());
        QCOMPARE(shop.give(shop.input(sale, {{"minyak", 1000}})), (Refund{0, 0, 22'000, 0}));
        QCOMPARE(shop.shifts->totals(shop.shiftId).expected(), 0);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void kasbon_punyaKasbonLain()
    {
        Counter shop;
        const auto sale = shop.sellOnCredit(shop.groceries(), shop.ani, 37'000).saleId;
        shop.sellOnCredit(shop.worth(40'000), shop.ani);
        QVERIFY(shop.customers->payInstallment(shop.ani, 25'000, PayMethod::Cash, shop.cashier()).ok());
        QCOMPARE(shop.give(shop.input(sale, {{"beras", 5000}})), (Refund{60'000, 0, 15'000, 0}));
        QCOMPARE(debtOf(*shop.db, shop.ani), 15'000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void kasbon_pernahDiikhlaskan()
    {
        Counter shop;
        const auto sale = shop.sellOnCredit(shop.groceries(), shop.ani, 37'000).saleId;
        QVERIFY(shop.customers->correctDebt(shop.ani, 0, u"Diikhlaskan"_s, shop.owner()).ok());
        QCOMPARE(shop.give(shop.input(sale, {{"beras", 5000}})), (Refund{0, 60'000, 15'000, 0}));
        QCOMPARE(shop.give(shop.input(sale, {{"minyak", 1000}})), (Refund{0, 0, 22'000, 0}));
        QCOMPARE(shop.shifts->totals(shop.shiftId).expected(), 0);
        QCOMPARE(debtOf(*shop.db, shop.ani), 0);
        QCOMPARE(shop.verifyAll(), QString());
    }

    // salah ketik lalu dibetulkan harus sama hasilnya dengan langsung benar
    void koreksiDibetulkan_data()
    {
        QTest::addColumn<QList<Rupiah>>("typed");
        QTest::newRow("salah orang") << QList<Rupiah>{0, 60'000};
        QTest::newRow("kelebihan nol") << QList<Rupiah>{1'000'000, 100'000};
        QTest::newRow("kurang nol") << QList<Rupiah>{10'000, 100'000};
        QTest::newRow("diikhlaskan sebagian") << QList<Rupiah>{0, 45'000};
        QTest::newRow("bolak-balik") << QList<Rupiah>{0, 90'000, 20'000, 75'000, 5000, 60'000};
    }

    void koreksiDibetulkan()
    {
        QFETCH(QList<Rupiah>, typed);
        for (const bool paid : {false, true}) {
            QList<Refund> refunds;
            QList<Rupiah> debts;
            for (const auto &amounts : {typed, QList<Rupiah>{typed.last()}}) {
                Counter shop;
                const auto sale = shop.sellOnCredit(shop.worth(60'000), shop.ani).saleId;
                for (const auto amount : amounts) {
                    if (amount != debtOf(*shop.db, shop.ani))
                        QVERIFY(shop.customers->correctDebt(shop.ani, amount, u"x"_s, shop.owner()).ok());
                }
                if (paid)
                    QVERIFY(shop.customers->payInstallment(shop.ani, typed.last(), PayMethod::Cash, shop.cashier()).ok());
                refunds << shop.give(shop.input(sale, {{"beras", 4000}}));
                debts << debtOf(*shop.db, shop.ani);
                QCOMPARE(shop.verifyAll(), QString());
            }
            QCOMPARE(refunds[0], refunds[1]);
            QCOMPARE(debts[0], debts[1]);
        }
    }

    void koreksiYangDibatalkan_tanpaBekas_data()
    {
        QTest::addColumn<int>("seed");
        for (const int seed : {1, 2, 3, 4, 5, 6})
            QTest::addRow("%d", seed) << seed;
    }

    // dua toko dengan kejadian yang sama, yang satu sering salah koreksi lalu langsung dikembalikan
    void koreksiYangDibatalkan_tanpaBekas()
    {
        QFETCH(int, seed);
        Counter plain, messy;
        QRandomGenerator random(seed), slips(seed + 100);
        QList<qint64> sales;
        int returned = 0;
        for (int step = 0; step < 60; ++step) {
            const auto debt = debtOf(*messy.db, messy.ani);
            if (const Rupiah wrong = slips.bounded(qint64(0), debt * 2 + 90'000); wrong != debt && slips.bounded(2)) {
                QVERIFY(messy.customers->correctDebt(messy.ani, wrong, u"x"_s, messy.owner()).ok());
                QVERIFY(messy.customers->correctDebt(messy.ani, debt, u"x"_s, messy.owner()).ok());
            }
            const int dice = random.bounded(10);
            const Rupiah amount = random.bounded(1, 100'000);
            const int qty = random.bounded(1, 4) * 1000;
            const auto sale = sales.isEmpty() ? 0 : sales[random.bounded(sales.size())];
            QList<Refund> refunds;
            for (auto *shop : {&plain, &messy}) {
                const auto now = debtOf(*shop->db, shop->ani);
                if (dice < 3) {
                    const auto id = shop->sellOnCredit(shop->worth(qty * 15), shop->ani, amount % (qty * 15)).saleId;
                    if (shop == &plain)
                        sales << id;
                } else if (dice < 5 && now > 0) {
                    QVERIFY(shop->customers->payInstallment(shop->ani, qMin(amount, now), PayMethod::Cash, shop->cashier()).ok());
                } else if (dice == 5 && amount != now) {
                    QVERIFY(shop->customers->correctDebt(shop->ani, amount, u"x"_s, shop->owner()).ok());
                } else if (dice > 5 && sale > 0) {
                    const auto in = shop->input(sale, {{"beras", 1000}});
                    if (shop->returns->preview(in).ok())
                        refunds << shop->give(in);
                }
            }
            if (!refunds.isEmpty()) {
                ++returned;
                QCOMPARE(refunds.size(), 2);
                QCOMPARE(refunds[1], refunds[0]);
            }
            QCOMPARE(debtOf(*messy.db, messy.ani), debtOf(*plain.db, plain.ani));
        }
        QVERIFY(returned > 5);
        QCOMPARE(messy.verifyAll(), QString());
    }

    void caraUangKembali()
    {
        Counter shop;
        const auto cash = shop.sell(shop.cart({{"mi", 5000}})).saleId;
        const auto qris = shop.sell(shop.cart({{"mi", 5000}}), PayMethod::Qris).saleId;
        for (const auto sale : {cash, qris}) {
            for (const auto method : {PayMethod::Qris, PayMethod::Debt})
                QCOMPARE(codeOf(shop.returns->preview(shop.input(sale, {{"mi", 1000}}, ReturnReason::WrongItem, method))), ErrorCode::InvalidRefund);
            QCOMPARE(shop.give(shop.input(sale, {{"mi", 1000}})), (Refund{0, 0, 3500, 0}));
            QCOMPARE(shop.give(shop.input(sale, {{"mi", 1000}}, ReturnReason::WrongItem, PayMethod::Transfer)), (Refund{0, 0, 0, 3500}));
        }
        QCOMPARE(shop.shifts->totals(shop.shiftId).refunds, 7000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void perluPemilik()
    {
        Counter shop;
        const auto sale = shop.sell(shop.cart({{"mi", 5000}})).saleId;
        QCOMPARE(codeOf(shop.returns->save(shop.input(sale, {{"mi", 1000}}), shop.cashier())), ErrorCode::NeedsOwner);
        shop.give(shop.input(sale, {{"mi", 1000}}));
        QVERIFY(shop.returns->save(shop.input(sale, {{"mi", 1000}}), shop.owner()).ok());
        const auto returns = shop.sales->receipt(sale)->returns;
        QCOMPARE(returns[0].by, u"Rina"_s);
        QCOMPARE(returns[0].allowedBy, u"Bu Siti"_s);
        QCOMPARE(returns[1].by, u"Bu Siti"_s);
        QCOMPARE(returns[1].allowedBy, u"Bu Siti"_s);
    }

    void batalDanRetur()
    {
        Counter shop;
        const auto voided = shop.sell(shop.cart({{"mi", 5000}}));
        shop.voidAll(voided);
        QCOMPARE(codeOf(shop.returns->save(shop.input(voided.saleId, {{"mi", 1000}}), shop.owner())), ErrorCode::AlreadyVoided);
        const auto sale = shop.sell(shop.cart({{"mi", 5000}})).saleId;
        shop.give(shop.input(sale, {{"mi", 1000}}));
        QCOMPARE(codeOf(shop.sales->voidSale(sale, VoidReason::WrongItem, {}, PayMethod::Cash, shop.owner())), ErrorCode::HasReturns);
        QCOMPARE(codeOf(shop.sales->voidPreview(sale, PayMethod::Cash)), ErrorCode::HasReturns);
        QCOMPARE(shop.rows(u"voids"_s), 1);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void besoknya()
    {
        Counter shop;
        const auto sale = shop.sell(shop.cart({{"mi", 5000}})).saleId;
        QVERIFY(shop.shifts->close(17'500, 17'500, {}, shop.cashier()).ok());
        shop.clock.t = at("2026-12-24T09:30:00");
        const auto next = shop.shifts->open(100'000, shop.cashier()).value();
        shop.give(shop.input(sale, {{"mi", 1000}}));
        QCOMPARE(shop.number(u"SELECT count(*) FROM returns WHERE day = '2026-12-24'"_s), 1);
        QCOMPARE(shop.shifts->totals(next).refunds, 3500);
        QCOMPARE(shop.shifts->closed().first().expected, 17'500);
        QCOMPARE(shop.sales->receipt(sale)->returns.first().at, at("2026-12-24T09:30:00"));
        QCOMPARE(shop.sales->list(u"2026-12-23"_s).first().returned, 3500);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void jamMundur_ditahan()
    {
        Counter shop;
        const auto sale = shop.sell(shop.cart({{"mi", 5000}})).saleId;
        const auto now = shop.clock.t;
        auto in = shop.input(sale, {{"mi", 1000}});
        shop.clock.t = now.addSecs(-300);
        shop.give(in);
        shop.clock.t = at("2020-01-01T07:05:00");
        QCOMPARE(codeOf(shop.returns->save(in, shop.owner())), ErrorCode::ClockBehind);
        QCOMPARE(shop.rows(u"returns"_s), 1);
        in.clockApproved = true;
        QVERIFY(shop.returns->save(in, shop.owner()).ok());
        QCOMPARE(shop.verifyAll(), QString());
    }

    void barangSudahDiarsipkan()
    {
        Counter shop;
        const auto sale = shop.sell(shop.cart({{"mi", 5000}})).saleId;
        QVERIFY(shop.catalog->setArchived(shop.id("mi"), true, shop.owner()).ok());
        shop.give(shop.input(sale, {{"mi", 1000}}));
        QCOMPARE(shop.state("mi").qty, 92'000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void struk_memuatRetur()
    {
        Counter shop;
        const auto sale = shop.sell(shop.mockCart(), PayMethod::Cash, 150'000).saleId;
        shop.clock.t = at("2026-12-23T14:20:00");
        shop.give(shop.input(sale, {{"mi", 2000}, {"telur", 200}}));
        const auto receipt = shop.sales->receipt(sale);
        QCOMPARE(receipt->returns.size(), 1);
        const auto &back = receipt->returns.first();
        QCOMPARE(back.at, at("2026-12-23T14:20:00"));
        QCOMPARE(back.total, 6890 + 5906);
        QCOMPARE(back.given, (MoneyBack{6890 + 5906, 0}));
        QCOMPARE(back.reason, ReturnReason::WrongItem);
        QCOMPARE(back.lines.size(), 2);
        QCOMPARE(back.lines[0].name, u"Mi goreng instan"_s);
        QCOMPARE(back.lines[0].unit, u"pcs"_s);
        QCOMPARE(back.lines[0].qty, 2000);
        QCOMPARE(back.lines[0].amount, 6890);
        QCOMPARE(back.lines[1].unit, u"kg"_s);
        QCOMPARE(shop.sales->list(u"2026-12-23"_s).first().returned, 12'796);
        QVERIFY(shop.sales->receipt(shop.sell(shop.cart({{"mi", 1000}})).saleId)->returns.isEmpty());
    }

    void gagalDiTengah_semuaBatal_data()
    {
        QTest::addColumn<QString>("trigger");
        QTest::newRow("laci") << u"CREATE TRIGGER uji BEFORE INSERT ON cash_moves BEGIN SELECT RAISE(ABORT, 'uji'); END"_s;
        QTest::newRow("kasbon") << u"CREATE TRIGGER uji BEFORE INSERT ON debt_entries BEGIN SELECT RAISE(ABORT, 'uji'); END"_s;
        QTest::newRow("baris") << u"CREATE TRIGGER uji BEFORE INSERT ON return_lines BEGIN SELECT RAISE(ABORT, 'uji'); END"_s;
        QTest::newRow("stok") << u"CREATE TRIGGER uji BEFORE INSERT ON stock_moves BEGIN SELECT RAISE(ABORT, 'uji'); END"_s;
    }

    void gagalDiTengah_semuaBatal()
    {
        QFETCH(QString, trigger);
        Counter shop;
        const auto sale = shop.sellOnCredit(shop.groceries(), shop.ani, 37'000).saleId;
        const auto before = shop.allStates();
        QVERIFY(shop.exec(trigger));
        QCOMPARE(codeOf(shop.returns->save(shop.input(sale, {{"beras", 5000}}), shop.owner())), ErrorCode::SaveFailed);
        QCOMPARE(shop.rows(u"returns"_s), 0);
        QCOMPARE(shop.allStates(), before);
        QCOMPARE(debtOf(*shop.db, shop.ani), 60'000);
        QVERIFY(shop.exec(u"DROP TRIGGER uji"_s));
        shop.give(shop.input(sale, {{"beras", 5000}}));
        QCOMPARE(shop.verifyAll(), QString());
    }
};

QTEST_GUILESS_MAIN(TstReturns)
#include "tst_returns.moc"
