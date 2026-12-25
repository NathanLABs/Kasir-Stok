#include "core/returns.h"

#include "core/auth.h"
#include "core/shifts.h"
#include "core/stock.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace ks {

struct ReturnService::Plan
{
    struct Line
    {
        qint64 saleLineId = 0;
        qint64 itemId = 0;
        Milli qty = 0;
        Rupiah amount = 0;
        Rupiah cost = 0;
    };

    QList<Line> lines;
    Refund refund;
    std::optional<qint64> customerId; // hanya untuk kasbon
    DebtSplit split;
};

QList<ReturnableLine> ReturnService::lines(qint64 saleId) const
{
    QList<ReturnableLine> list;
    Query q(m_db, u"SELECT l.id, l.item_name, l.qty, l.unit_name, l.kind, b.name, l.base_qty, l.amount - l.discount_share,"
                  " (SELECT coalesce(sum(base_qty), 0) FROM return_lines WHERE sale_line_id = l.id),"
                  " (SELECT coalesce(sum(amount), 0) FROM return_lines WHERE sale_line_id = l.id)"
                  " FROM sale_lines l JOIN item_units b ON b.item_id = l.item_id AND b.is_base = 1 WHERE l.sale_id = ? ORDER BY l.position"_s,
            {saleId});
    while (q.next())
        list << ReturnableLine{q.i64(0), q.text(1), formatQty(q.i64(2)) + u' ' + q.text(3), SellKind(q.i32(4)), q.text(5), q.i64(6),
                               q.i64(8), q.i64(7), q.i64(9)};
    return list;
}

Result<ReturnService::Plan> ReturnService::plan(const ReturnInput &input) const
{
    Query sale(m_db, u"SELECT EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id),"
                     " (SELECT customer_id FROM debt_entries WHERE sale_id = s.id AND kind = 0) FROM sales s WHERE s.id = ?"_s,
               {input.saleId});
    if (!sale.next())
        return {ErrorCode::SaveFailed, {}, u"transaksi tidak ada"_s};
    if (sale.flag(0))
        return ErrorCode::AlreadyVoided;
    Plan plan;
    plan.customerId = sale.maybe(1);
    if (!plan.customerId && input.refund != PayMethod::Cash && input.refund != PayMethod::Transfer)
        return ErrorCode::InvalidRefund;

    QList<ReturnLine> wanted; // baris yang sama dijumlahkan
    for (const auto &line : input.lines) {
        if (line.baseQty < 0)
            return ErrorCode::InvalidQty;
        const auto same = std::find_if(wanted.begin(), wanted.end(), [&](const ReturnLine &w) { return w.saleLineId == line.saleLineId; });
        if (same != wanted.end())
            same->baseQty += line.baseQty;
        else if (line.baseQty > 0)
            wanted << line;
    }
    if (wanted.isEmpty())
        return ErrorCode::NothingToReturn;

    Rupiah total = 0;
    for (const auto &line : wanted) {
        Query q(m_db, u"SELECT l.item_id, l.item_name, l.kind, b.name, l.base_qty, l.amount - l.discount_share, l.cost,"
                      " (SELECT coalesce(sum(base_qty), 0) FROM return_lines WHERE sale_line_id = l.id),"
                      " (SELECT coalesce(sum(amount), 0) FROM return_lines WHERE sale_line_id = l.id),"
                      " (SELECT coalesce(sum(cost), 0) FROM return_lines WHERE sale_line_id = l.id)"
                      " FROM sale_lines l JOIN item_units b ON b.item_id = l.item_id AND b.is_base = 1 WHERE l.id = ? AND l.sale_id = ?"_s,
                {line.saleLineId, input.saleId});
        if (!q.next())
            return {ErrorCode::SaveFailed, {}, u"baris itu bukan dari transaksi ini"_s};
        if (SellKind(q.i32(2)) == SellKind::Count && line.baseQty % 1000 != 0)
            return ErrorCode::InvalidQty;
        const Milli sold = q.i64(4), before = q.i64(7), after = before + line.baseQty;
        if (after > sold)
            return {ErrorCode::ReturnTooMuch, {q.text(1), formatQty(sold - before) + u' ' + q.text(3)}};
        // Dihitung dari jumlah yang sudah kembali seluruhnya, jadi retur terakhir mengambil sisa pembulatannya.
        const Rupiah amount = mulDivRound(q.i64(5), after, sold) - q.i64(8);
        const Rupiah cost = mulDivRound(q.i64(6), after, sold) - q.i64(9);
        plan.lines << Plan::Line{line.saleLineId, q.i64(0), line.baseQty, amount, cost};
        total += amount;
    }
    if (plan.customerId) {
        plan.split = splitDebt(m_db, *plan.customerId, input.saleId, total);
        plan.refund = {plan.split.debt, plan.split.forgiven, plan.split.installments + plan.split.down, 0};
    } else {
        (input.refund == PayMethod::Cash ? plan.refund.cash : plan.refund.transfer) = total;
    }
    return plan;
}

Result<Refund> ReturnService::preview(const ReturnInput &input) const
{
    const auto made = plan(input);
    return made.ok() ? Result<Refund>(made.value().refund) : made.error();
}

Result<Refund> ReturnService::save(const ReturnInput &input, const Actor &actor)
{
    if (!m_auth.allowed(actor))
        return ErrorCode::NeedsOwner;
    const auto note = input.note.simplified();
    if (input.reason == ReturnReason::Other && note.isEmpty())
        return ErrorCode::NoteRequired;

    Transaction transaction(m_db);
    const auto made = plan(input);
    if (!made.ok())
        return made.error();
    const auto &[lines, refund, customerId, split] = made.value();

    const auto now = m_clock.now();
    // Kalau Pemilik sendiri yang menerima returnya, dialah yang mengizinkan.
    const Query saved(m_db,
                      u"INSERT INTO returns(sale_id, at, day, user_id, approved_by, reason, note, total, to_debt, to_cash, to_transfer)"
                      " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
                      {input.saleId, toStored(now), dayKey(now), actor.userId, actor.approvedBy.value_or(actor.userId), int(input.reason), note,
                       refund.total(), refund.debt + refund.forgiven, refund.cash, refund.transfer});
    if (!saved.ok())
        return {ErrorCode::SaveFailed, {}, saved.error()};
    const auto returnId = saved.lastId();

    for (const auto &line : lines) {
        const Query row(m_db, u"INSERT INTO return_lines(return_id, sale_line_id, base_qty, amount, cost) VALUES (?, ?, ?, ?, ?)"_s,
                        {returnId, line.saleLineId, line.qty, line.amount, line.cost});
        if (!row.ok())
            return {ErrorCode::SaveFailed, {}, row.error()};
        if (const auto back = applyMove(m_db, m_clock, {line.itemId, MoveKind::Return, line.qty, line.cost, input.saleId}, actor); !back.ok())
            return back.error();
        if (input.reason != ReturnReason::Damaged)
            continue;
        const auto out = applyMove(m_db, m_clock,
                                   {line.itemId, MoveKind::Correction, -line.qty, {}, input.saleId, int(CorrectionReason::Damaged), note}, actor);
        if (!out.ok())
            return out.error();
    }
    if (customerId) {
        if (const auto owed = applyDebtSplit(m_db, m_clock, split, *customerId, input.saleId, returnId, DebtKind::Return, actor); !owed.ok())
            return owed.error();
    }
    if (const auto given = applyCash(m_db, m_clock, {CashKind::Return, -refund.cash, input.saleId, returnId}, actor); !given.ok())
        return given.error();
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return refund;
}

} // namespace ks
