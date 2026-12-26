#include "support.h"

#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

ErrorCode codeOf(const auto &result)
{
    return result.ok() ? ErrorCode::Count : result.error().code;
}

struct Book : Shop
{
    Book()
    {
        shiftId = shifts->open(0, cashier()).value();
        ani = add(u"Bu Ani"_s);
    }
    qint64 add(const QString &name, const QString &phone = {}, Rupiah debt = 0)
    {
        const auto saved = customers->save({0, name, phone}, cashier());
        if (!saved.ok())
            qFatal("Pelanggan contoh gagal disimpan");
        if (debt > 0)
            owes(saved.value(), debt);
        return saved.value();
    }
    void owes(qint64 id, Rupiah debt) { QVERIFY(customers->correctDebt(id, debt, u"Kasbon lama dari buku"_s, owner()).ok()); }
    Rupiah debt(qint64 id) const { return debtOf(*db, id); }

    qint64 ani = 0;
    qint64 shiftId = 0;
};

} // namespace

class TstCustomers : public QObject
{
    Q_OBJECT
private slots:
    void namaWajibDanUnik()
    {
        Book shop;
        QCOMPARE(codeOf(shop.customers->save({0, u"   "_s}, shop.cashier())), ErrorCode::NameRequired);
        const auto twin = shop.customers->save({0, u" bu   ANI "_s}, shop.cashier());
        QCOMPARE(codeOf(twin), ErrorCode::NameTaken);
        QCOMPARE(twin.error().args, QStringList{u"Bu Ani"_s});
        QCOMPARE(shop.customers->save({shop.ani, u"Bu ANI "_s, u" 0812  3456 "_s}, shop.cashier()).value(), shop.ani);
        QCOMPARE(shop.customers->customer(shop.ani)->name, u"Bu ANI"_s);
        QCOMPARE(shop.customers->customer(shop.ani)->phone, u"0812 3456"_s);
        const auto budi = shop.add(u"Pak Budi"_s);
        QCOMPARE(codeOf(shop.customers->save({budi, u"bu ani"_s}, shop.cashier())), ErrorCode::NameTaken);
        QCOMPARE(codeOf(shop.customers->save({99, u"Entah"_s}, shop.cashier())), ErrorCode::SaveFailed);
        QVERIFY(!shop.customers->customer(99));
    }

    void cicilan_mengurangiSisa()
    {
        Book shop;
        shop.owes(shop.ani, 60'000);
        QCOMPARE(shop.shifts->totals(shop.shiftId).expected(), 0);
        shop.clock.t = at("2026-12-23T15:00:00");
        QCOMPARE(shop.customers->payInstallment(shop.ani, 25'000, PayMethod::Cash, shop.cashier()).value(), 35'000);
        QCOMPARE(shop.shifts->totals(shop.shiftId).installments, 25'000);
        QCOMPARE(shop.customers->payInstallment(shop.ani, 5000, PayMethod::Qris, shop.cashier()).value(), 30'000);
        QCOMPARE(shop.shifts->totals(shop.shiftId).installments, 25'000);
        const auto tooMuch = shop.customers->payInstallment(shop.ani, 30'001, PayMethod::Cash, shop.cashier());
        QCOMPARE(codeOf(tooMuch), ErrorCode::InstallmentTooHigh);
        QCOMPARE(tooMuch.error().args, QStringList{u"30.000"_s});
        QCOMPARE(shop.customers->payInstallment(shop.ani, 30'000, PayMethod::Transfer, shop.cashier()).value(), 0);
        const auto ani = shop.customers->customer(shop.ani);
        QCOMPARE(ani->debt, 0);
        QCOMPARE(ani->lastAt, std::optional(shop.clock.now()));
        QCOMPARE(shop.verifyAll(), QString());
    }

    void cicilan_sebelumKasirDibuka()
    {
        Book shop;
        shop.owes(shop.ani, 60'000);
        QVERIFY(shop.shifts->close(0, 0, {}, shop.cashier()).ok());
        QCOMPARE(shop.customers->payInstallment(shop.ani, 10'000, PayMethod::Cash, shop.cashier()).value(), 50'000);
        QCOMPARE(shop.number(u"SELECT count(*) FROM cash_moves WHERE shift_id IS NULL AND kind = 1 AND amount = 10000"_s), 1);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void cicilan_isianSalah()
    {
        Book shop;
        shop.owes(shop.ani, 60'000);
        const auto pay = [&](Rupiah amount, PayMethod method) { return codeOf(shop.customers->payInstallment(shop.ani, amount, method, shop.cashier())); };
        QCOMPARE(pay(0, PayMethod::Cash), ErrorCode::AmountRequired);
        QCOMPARE(pay(-1, PayMethod::Cash), ErrorCode::AmountRequired);
        QCOMPARE(pay(1000, PayMethod::Debt), ErrorCode::InvalidRefund);
        QCOMPARE(codeOf(shop.customers->payInstallment(99, 1000, PayMethod::Cash, shop.cashier())), ErrorCode::InstallmentTooHigh);
        QCOMPARE(shop.debt(shop.ani), 60'000);
        QCOMPARE(shop.number(u"SELECT count(*) FROM cash_moves"_s), 0);
    }

    void cicilanGagalDicatat_batalSemua()
    {
        Book shop;
        shop.owes(shop.ani, 60'000);
        QVERIFY(shop.exec(u"CREATE TRIGGER uji BEFORE INSERT ON cash_moves BEGIN SELECT RAISE(ABORT, 'uji'); END"_s));
        QCOMPARE(codeOf(shop.customers->payInstallment(shop.ani, 10'000, PayMethod::Cash, shop.cashier())), ErrorCode::SaveFailed);
        QCOMPARE(shop.debt(shop.ani), 60'000);
    }

    void koreksi_hanyaPemilik()
    {
        Book shop;
        QCOMPARE(codeOf(shop.customers->correctDebt(shop.ani, 150'000, u"Kasbon lama"_s, shop.cashier())), ErrorCode::NeedsOwner);
        QCOMPARE(shop.debt(shop.ani), 0);
        QVERIFY(shop.customers->correctDebt(shop.ani, 150'000, u"Kasbon lama"_s, shop.approvedByOwner()).ok());
        const auto entry = shop.customers->entries(shop.ani).first();
        QCOMPARE(entry.userName, u"Rina"_s);
        QCOMPARE(entry.approvedByName, u"Bu Siti"_s);
    }

    void koreksi_naikDanTurun()
    {
        Book shop;
        const auto correct = [&](Rupiah actual, const QString &note) { return codeOf(shop.customers->correctDebt(shop.ani, actual, note, shop.owner())); };
        QCOMPARE(correct(150'000, u" Kasbon lama  dari buku "_s), ErrorCode::Count);
        QCOMPARE(shop.debt(shop.ani), 150'000);
        QCOMPARE(correct(150'000, u"x"_s), ErrorCode::NothingToChange);
        QCOMPARE(correct(100'000, u"  "_s), ErrorCode::NoteRequired);
        QCOMPARE(correct(-1, u"x"_s), ErrorCode::AmountRequired);
        QCOMPARE(correct(kMaxPrice + 1, u"x"_s), ErrorCode::AmountTooHigh);
        QCOMPARE(correct(0, u"Diikhlaskan"_s), ErrorCode::Count);
        QCOMPARE(shop.debt(shop.ani), 0);
        const auto entries = shop.customers->entries(shop.ani);
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries[0].amount, -150'000);
        QCOMPARE(entries[1].amount, 150'000);
        QCOMPARE(entries[1].note, u"Kasbon lama dari buku"_s);
        QCOMPARE(shop.number(u"SELECT count(*) FROM cash_moves"_s), 0);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void yangPalingLamaDulu()
    {
        Book shop;
        shop.owes(shop.ani, 150'000);
        shop.owes(shop.ani, 190'000);
        QVERIFY(shop.customers->payInstallment(shop.ani, 100'000, PayMethod::Cash, shop.cashier()).ok());
        QVERIFY(shop.customers->correctDebt(shop.ani, 30'000, u"Diikhlaskan sebagian"_s, shop.owner()).ok());
        const auto items = debtItems(*shop.db, shop.ani);
        QCOMPARE(items.size(), 2);
        QCOMPARE(items[0].open, 0);
        QCOMPARE(items[0].paid, 100'000);
        QCOMPARE(items[0].forgiven, 50'000);
        QCOMPARE(items[1].open, 30'000);
        QCOMPARE(items[1].paid, 0);
        QCOMPARE(items[1].forgiven, 10'000);
        QVERIFY(!items[1].saleId);
        QVERIFY(debtItems(*shop.db, 99).isEmpty());
    }

    void daftar_yangMasihBerkasbonDulu()
    {
        Book shop;
        shop.add(u"Zaki"_s, u"0812-1111"_s, 10'000);
        shop.add(u"budi"_s, {}, 5000);
        const auto names = [&](const QString &text) {
            QStringList list;
            for (const auto &c : shop.customers->list(text))
                list << c.name;
            return list;
        };
        QCOMPARE(names({}), (QStringList{u"budi"_s, u"Zaki"_s, u"Bu Ani"_s}));
        QCOMPARE(names(u"0812"_s), QStringList{u"Zaki"_s});
        QCOMPARE(names(u" ani  BU"_s), QStringList{u"Bu Ani"_s});
        QCOMPARE(names(u"%"_s), QStringList());
        QCOMPARE(shop.customers->list({}).first().debt, 5000);
        QVERIFY(!shop.customers->list(u"ani"_s).first().lastAt);
    }

    void pencarian_yangPalingMiripDulu()
    {
        Book shop;
        shop.add(u"Wati"_s, u"0813-5555"_s, 50'000);
        shop.add(u"Bu Hartati"_s);
        shop.add(u"Bu Ati Warung"_s, {}, 20'000);
        shop.add(u"Ati"_s);
        const auto names = [&](const QString &text) {
            QStringList list;
            for (const auto &c : shop.customers->list(text))
                list << c.name;
            return list;
        };
        QCOMPARE(names(u" ati "_s), (QStringList{u"Ati"_s, u"Bu Ati Warung"_s, u"Wati"_s, u"Bu Hartati"_s}));
        QCOMPARE(names(u"ati bu"_s), (QStringList{u"Bu Ati Warung"_s, u"Bu Hartati"_s}));
        const auto close = [&](const QString &text) { return isCloseMatch(shop.customers->list(text).first(), text); };
        QVERIFY(close(u"Ati"_s));
        QVERIFY(close(u"war"_s));
        QVERIFY(close(u"5555"_s));
        QVERIFY(!close(u"rtati"_s));
        QVERIFY(!close(u"13"_s));
    }

    void riwayat_lengkap()
    {
        Book shop;
        shop.owes(shop.ani, 60'000);
        shop.clock.t = at("2026-12-24T09:00:00");
        QVERIFY(shop.customers->payInstallment(shop.ani, 25'000, PayMethod::Qris, shop.cashier()).ok());
        const auto entries = shop.customers->entries(shop.ani);
        QCOMPARE(entries.size(), 2);
        QCOMPARE(entries[0].kind, DebtKind::Installment);
        QCOMPARE(entries[0].amount, -25'000);
        QCOMPARE(entries[0].method, std::optional(PayMethod::Qris));
        QCOMPARE(entries[0].at, at("2026-12-24T09:00:00"));
        QCOMPARE(entries[0].userName, u"Rina"_s);
        QVERIFY(entries[0].approvedByName.isEmpty());
        QVERIFY(!entries[0].saleNumber);
        QCOMPARE(entries[1].kind, DebtKind::Correction);
        QVERIFY(!entries[1].method);
        QCOMPARE(shop.customers->entries(shop.ani, 1, 1).first().kind, DebtKind::Correction);
    }

    void sisaTidakPernahMinus()
    {
        Book shop;
        Transaction transaction(*shop.db);
        const auto low = applyDebt(*shop.db, shop.clock, {shop.ani, DebtKind::Installment, -1, {}, {}, PayMethod::Cash}, shop.cashier());
        QCOMPARE(codeOf(low), ErrorCode::InstallmentTooHigh);
        QCOMPARE(shop.number(u"SELECT count(*) FROM debt_entries"_s), 0);
        QVERIFY(applyDebt(*shop.db, shop.clock, {shop.ani, DebtKind::Correction, 0}, shop.owner()).ok());
        QCOMPARE(shop.number(u"SELECT count(*) FROM debt_entries"_s), 0);
    }

    void log_tanpaNamaPelanggan()
    {
        Book shop;
        const auto secret = shop.add(u"Rahasia Sekali"_s, u"0899-7777"_s, 50'000);
        QVERIFY(shop.customers->save({secret, u"Rahasia Baru"_s, u"0899-7777"_s}, shop.cashier()).ok());
        QVERIFY(shop.customers->correctDebt(secret, 0, u"Diikhlaskan"_s, shop.owner()).ok());
        QCOMPARE(shop.number(u"SELECT count(*) FROM audit_log WHERE detail LIKE '%Rahasia%' OR detail LIKE '%0899%'"_s), 0);
        QVERIFY(shop.number(u"SELECT count(*) FROM audit_log WHERE action IN ('customer.save', 'debt.correct')"_s) >= 4);
        QVERIFY(shop.exec(u"CREATE TRIGGER uji BEFORE INSERT ON customers BEGIN SELECT RAISE(ABORT, 'uji'); END"_s));
        const auto failed = shop.customers->save({0, u"Rahasia Lagi"_s, u"0899-1"_s}, shop.cashier());
        QCOMPARE(codeOf(failed), ErrorCode::SaveFailed);
        QVERIFY2(!failed.error().detail.contains(u"Rahasia"_s) && !failed.error().detail.contains(u"0899"_s), qPrintable(failed.error().detail));
    }
};

QTEST_GUILESS_MAIN(TstCustomers)
#include "tst_customers.moc"
