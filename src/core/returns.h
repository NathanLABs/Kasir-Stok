#pragma once

#include "core/customers.h"
#include "core/sales.h"

namespace ks {

// dalam satuan dasar, supaya isi dus bisa dikembalikan sebagian
struct ReturnableLine
{
    qint64 saleLineId = 0;
    QString itemName;
    QString soldAs;
    SellKind kind = SellKind::Count;
    QString baseUnit;
    Milli baseQty = 0;
    Milli returnedQty = 0;
    Rupiah net = 0;
    Rupiah returnedAmount = 0;
};

struct ReturnLine
{
    qint64 saleLineId = 0;
    Milli baseQty = 0;
};

struct ReturnInput
{
    qint64 saleId = 0;
    QList<ReturnLine> lines;
    ReturnReason reason = ReturnReason::WrongItem;
    QString note = {};
    PayMethod refund = PayMethod::Cash;
    bool clockApproved = false;
};

class ReturnService
{
public:
    ReturnService(Database &db, const Clock &clock, const AuthService &auth) : m_db(db), m_clock(clock), m_auth(auth) {}

    QList<ReturnableLine> lines(qint64 saleId) const;
    Result<Refund> preview(const ReturnInput &input) const;
    Result<Refund> save(const ReturnInput &input, const Actor &actor);

private:
    struct Plan;
    Result<Plan> plan(const ReturnInput &input) const;

    Database &m_db;
    const Clock &m_clock;
    const AuthService &m_auth;
};

} // namespace ks
