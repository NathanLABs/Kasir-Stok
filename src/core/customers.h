#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"
#include "core/money.h"
#include "core/paymethod.h"

namespace ks {

class AuthService;

struct Customer
{
    qint64 id = 0;
    QString name;
    QString phone;
    Rupiah debt = 0;
    std::optional<QDateTime> lastAt;
};

// false = tulisannya cuma ada di tengah kata, misalnya "ati" di "Wati"
bool isCloseMatch(const Customer &customer, const QString &text);

// Belanja, Cicilan, Batal, Retur, Dikembalikan, Koreksi
enum class DebtKind { Sale = 0, Installment = 1, Void = 2, Return = 3, Refund = 4, Correction = 5 };

struct DebtRequest
{
    qint64 customerId = 0;
    DebtKind kind = DebtKind::Sale;
    Rupiah amount = 0; // minus = kasbonnya berkurang
    std::optional<qint64> saleId = {};
    std::optional<qint64> returnId = {};
    std::optional<PayMethod> method = {};
    QString note = {};
};

// kasbon hanya boleh berubah lewat sini, di dalam Transaction
Result<void> applyDebt(Database &db, const Clock &clock, const DebtRequest &request, const Actor &actor);

Rupiah debtOf(const Database &db, qint64 customerId);

struct DebtItem
{
    std::optional<qint64> saleId;
    Rupiah open = 0;
    Rupiah paid = 0;
    Rupiah forgiven = 0; // diikhlaskan
};

QList<DebtItem> debtItems(const Database &db, qint64 customerId);

// jumlahnya sama dengan harga barang yang kembali
struct DebtSplit
{
    Rupiah debt = 0;
    Rupiah forgiven = 0;
    Rupiah installments = 0;
    Rupiah down = 0;
};

DebtSplit splitDebt(const Database &db, qint64 customerId, qint64 saleId, Rupiah amount);
Result<void> applyDebtSplit(Database &db, const Clock &clock, const DebtSplit &split, qint64 customerId, qint64 saleId,
                            std::optional<qint64> returnId, DebtKind kind, const Actor &actor);

struct DebtEntry
{
    qint64 id = 0;
    QDateTime at;
    DebtKind kind = DebtKind::Sale;
    Rupiah amount = 0;
    std::optional<int> saleNumber;
    QString saleDay;
    std::optional<PayMethod> method;
    QString note;
    QString userName;
    QString approvedByName;
};

class CustomerService
{
public:
    CustomerService(Database &db, const Clock &clock, const AuthService &auth) : m_db(db), m_clock(clock), m_auth(auth) {}

    QList<Customer> list(const QString &text = {}) const;
    std::optional<Customer> customer(qint64 id) const;
    Result<qint64> save(const Customer &draft, const Actor &actor);

    Result<Rupiah> payInstallment(qint64 id, Rupiah amount, PayMethod method, const Actor &actor);
    Result<void> correctDebt(qint64 id, Rupiah actual, const QString &note, const Actor &actor);

    QList<DebtEntry> entries(qint64 id, int limit = 200, int offset = 0) const;

private:
    Database &m_db;
    const Clock &m_clock;
    const AuthService &m_auth;
};

} // namespace ks
