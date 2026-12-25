#include "core/shifts.h"

#include "core/audit.h"
#include "core/catalog.h"
#include "core/settings.h"

using namespace Qt::StringLiterals;

namespace ks {

namespace {

#define KS_SHIFT_COLUMNS                                                                                               \
    u"s.id, s.opened_at, o.name, s.opening, s.closed_at, c.name, s.counted, s.counts, s.note,"                         \
    " coalesce(s.expected, s.opening + (SELECT coalesce(sum(amount), 0) FROM cash_moves WHERE shift_id = s.id))"       \
    " FROM shifts s JOIN users o ON o.id = s.opened_by LEFT JOIN users c ON c.id = s.closed_by"

const auto kSkipped = u"shift.skipped"_s;

Shift read(const Query &q)
{
    Shift s;
    s.id = q.i64(0);
    s.openedAt = fromStored(q.i64(1));
    s.openedBy = q.text(2);
    s.opening = q.i64(3);
    if (!q.isNull(4))
        s.closedAt = fromStored(q.i64(4));
    s.closedBy = q.text(5);
    s.counted = q.i64(6);
    s.counts = q.i32(7);
    s.note = q.text(8);
    s.expected = q.i64(9);
    return s;
}

} // namespace

Result<void> applyCash(Database &db, const Clock &clock, const CashRequest &request, const Actor &actor)
{
    if (request.amount == 0)
        return {};
    const auto now = clock.now();
    const Query saved(db,
                      u"INSERT INTO cash_moves(shift_id, at, day, kind, amount, sale_id, return_id, customer_id, note, user_id, approved_by)"
                      " VALUES ((SELECT id FROM shifts WHERE is_open = 1), ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
                      {toStored(now), dayKey(now), int(request.kind), request.amount, orNull(request.saleId), orNull(request.returnId),
                       orNull(request.customerId), request.note.simplified(), actor.userId, orNull(actor.approvedBy)});
    if (!saved.ok())
        return {ErrorCode::SaveFailed, {}, saved.error()};
    return {};
}

std::optional<Shift> ShiftService::current() const
{
    Query q(m_db, u"SELECT " KS_SHIFT_COLUMNS u" WHERE s.is_open = 1"_s);
    return q.next() ? std::optional(read(q)) : std::nullopt;
}

std::optional<Shift> ShiftService::shift(qint64 id) const
{
    Query q(m_db, u"SELECT " KS_SHIFT_COLUMNS u" WHERE s.id = ?"_s, {id});
    return q.next() ? std::optional(read(q)) : std::nullopt;
}

QList<Shift> ShiftService::closed(int limit) const
{
    QList<Shift> list;
    Query q(m_db, u"SELECT " KS_SHIFT_COLUMNS u" WHERE s.is_open IS NULL ORDER BY s.id DESC LIMIT ?"_s, {limit});
    while (q.next())
        list << read(q);
    return list;
}

bool ShiftService::wantsOpening() const
{
    const Settings settings(m_db);
    return settings.cashier().askOpening && !current() && settings.raw(kSkipped) != dayKey(m_clock.now());
}

Result<void> ShiftService::skipOpening()
{
    return Settings(m_db).setRaw({{kSkipped, dayKey(m_clock.now())}});
}

Result<qint64> ShiftService::open(Rupiah opening, const Actor &actor)
{
    if (opening < 0)
        return ErrorCode::AmountRequired;
    if (opening > kMaxPrice)
        return ErrorCode::AmountTooHigh;
    Transaction transaction(m_db);
    if (current())
        return ErrorCode::ShiftAlreadyOpen;
    const auto now = m_clock.now();
    const Query saved(m_db, u"INSERT INTO shifts(is_open, opened_at, opened_day, opened_by, opening) VALUES (1, ?, ?, ?, ?)"_s,
                      {toStored(now), dayKey(now), actor.userId, opening});
    if (!saved.ok())
        return {ErrorCode::SaveFailed, {}, saved.error()};
    const auto id = saved.lastId();
    if (!audit(m_db, m_clock, actor, u"shift.open"_s, {{u"shift"_s, id}, {u"opening"_s, opening}}) || !transaction.commit())
        return ErrorCode::SaveFailed;
    return id;
}

Result<void> ShiftService::addCash(CashKind kind, Rupiah amount, const QString &note, const Actor &actor)
{
    if (amount <= 0)
        return ErrorCode::AmountRequired;
    if (amount > kMaxPrice)
        return ErrorCode::AmountTooHigh;
    if (note.simplified().isEmpty())
        return ErrorCode::NoteRequired;
    Transaction transaction(m_db);
    if (!current())
        return ErrorCode::ShiftNotOpen;
    const bool out = kind == CashKind::Out;
    if (auto saved = applyCash(m_db, m_clock, {out ? CashKind::Out : CashKind::In, out ? -amount : amount, {}, {}, {}, note}, actor); !saved.ok())
        return saved;
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return {};
}

QList<CashMove> ShiftService::handMoves(qint64 shiftId) const
{
    QList<CashMove> list;
    Query q(m_db, u"SELECT m.id, m.at, m.kind, m.amount, m.note, u.name FROM cash_moves m JOIN users u ON u.id = m.user_id"
                  " WHERE m.shift_id = ? AND m.kind IN (2, 3) ORDER BY m.id"_s,
            {shiftId});
    while (q.next())
        list << CashMove{q.i64(0), fromStored(q.i64(1)), CashKind(q.i32(2)), q.i64(3), q.text(4), q.text(5)};
    return list;
}

Result<ShiftCount> ShiftService::count(Rupiah counted, const Actor &actor)
{
    if (counted < 0)
        return ErrorCode::AmountRequired;
    if (counted > kMaxPrice)
        return ErrorCode::AmountTooHigh;
    Transaction transaction(m_db);
    const auto shift = current();
    if (!shift)
        return ErrorCode::ShiftNotOpen;
    const Query seen(m_db, u"UPDATE shifts SET counts = counts + 1 WHERE is_open = 1"_s);
    if (!seen.ok()
        || !audit(m_db, m_clock, actor, u"shift.count"_s, {{u"shift"_s, shift->id}, {u"counted"_s, counted}, {u"expected"_s, shift->expected}})
        || !transaction.commit())
        return {ErrorCode::SaveFailed, {}, seen.error()};
    return ShiftCount{shift->expected, counted - shift->expected};
}

Result<void> ShiftService::close(Rupiah counted, Rupiah seenExpected, const QString &note, const Actor &actor)
{
    if (counted < 0)
        return ErrorCode::AmountRequired;
    if (counted > kMaxPrice)
        return ErrorCode::AmountTooHigh;
    Transaction transaction(m_db);
    const auto shift = current();
    if (!shift)
        return ErrorCode::ShiftNotOpen;
    if (shift->expected != seenExpected)
        return ErrorCode::ShiftChanged;
    const Query saved(m_db,
                      u"UPDATE shifts SET is_open = NULL, closed_at = ?, closed_by = ?, expected = ?, counted = ?, note = ? WHERE is_open = 1"_s,
                      {toStored(m_clock.now()), actor.userId, shift->expected, counted, note.simplified()});
    if (!saved.ok() || !audit(m_db, m_clock, actor, u"shift.close"_s, {{u"shift"_s, shift->id}}) || !transaction.commit())
        return {ErrorCode::SaveFailed, {}, saved.error()};
    return {};
}

ShiftTotals ShiftService::totals(qint64 shiftId) const
{
    ShiftTotals totals;
    Query opening(m_db, u"SELECT opening FROM shifts WHERE id = ?"_s, {shiftId});
    if (opening.next())
        totals.opening = opening.i64(0);
    Query q(m_db, u"SELECT kind, sum(amount) FROM cash_moves WHERE shift_id = ? GROUP BY kind"_s, {shiftId});
    while (q.next()) {
        const Rupiah amount = q.i64(1);
        switch (CashKind(q.i32(0))) {
        case CashKind::Sale:
            totals.sales += amount;
            break;
        case CashKind::Installment:
            totals.installments += amount;
            break;
        case CashKind::In:
            totals.in += amount;
            break;
        case CashKind::Out:
            totals.out -= amount;
            break;
        case CashKind::Void:
        case CashKind::Return:
            totals.refunds -= amount;
            break;
        }
    }
    return totals;
}

} // namespace ks
