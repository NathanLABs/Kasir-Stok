#include "core/stock.h"

#include "core/auth.h"
#include "core/catalog.h"
#include "core/costing.h"

using namespace Qt::StringLiterals;

namespace ks {

namespace {

bool plausibleCost(Rupiah cost, Milli baseQty)
{
    return cost <= mulDiv(kMaxPrice, baseQty, 1000).quotient;
}

} // namespace

Result<Rupiah> applyMove(Database &db, const Clock &clock, const MoveRequest &request, const Actor &actor)
{
    Query q(db, u"SELECT i.name, u.name, i.stock_qty, i.stock_value, i.last_unit_cost, i.has_cost"
                " FROM items i JOIN item_units u ON u.item_id = i.id AND u.is_base = 1 WHERE i.id = ?"_s,
            {request.itemId});
    if (!q.next())
        return {ErrorCode::SaveFailed, {}, u"barang tidak ada"_s};
    const StockState before{q.i64(2), q.i64(3), q.i64(4), q.flag(5)};
    StockState after = before;

    Rupiah moved = 0;
    if (request.qty < 0) {
        if (-request.qty > before.qty)
            return {ErrorCode::OutOfStock, {q.text(0), formatQty(before.qty) + u' ' + q.text(1)}};
        if (request.value && (*request.value < 0 || *request.value > before.value || (-request.qty == before.qty && *request.value != before.value)))
            return ErrorCode::InvalidQty;
        if (request.value)
            takeStockAt(after, -request.qty, moved = *request.value);
        else
            moved = takeStock(after, -request.qty);
    } else {
        if (request.qty == 0 || !request.value || *request.value < 0)
            return ErrorCode::InvalidQty;
        moved = *request.value;
        putStock(after, request.qty, moved);
    }

    // cek nilai lama, supaya yang bentrok gagal dan tidak menimpa
    const Query updated(db, u"UPDATE items SET stock_qty = ?, stock_value = ?, last_unit_cost = ?, has_cost = ?"
                            " WHERE id = ? AND stock_qty = ? AND stock_value = ?"_s,
                        {after.qty, after.value, after.lastUnitCost, after.hasCost, request.itemId, before.qty, before.value});
    if (!updated.ok() || updated.changed() != 1)
        return {ErrorCode::SaveFailed, {}, updated.error()};

    const auto now = clock.now();
    const Query logged(db,
                       u"INSERT INTO stock_moves(item_id, at, day, kind, qty, value, balance_qty, balance_value,"
                       " sale_id, reason, note, user_id, approved_by) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
                       {request.itemId, toStored(now), dayKey(now), int(request.kind), request.qty,
                        request.qty < 0 ? -moved : moved, after.qty, after.value, orNull(request.saleId),
                        request.reason ? QVariant(*request.reason) : QVariant(QMetaType(QMetaType::Int)),
                        request.note, actor.userId, orNull(actor.approvedBy)});
    if (!logged.ok())
        return {ErrorCode::SaveFailed, {}, logged.error()};
    return moved;
}

Result<void> applyDamaged(Database &db, const Clock &clock, const MoveRequest &request, const Actor &actor)
{
    Query q(db, u"SELECT last_unit_cost FROM items WHERE id = ?"_s, {request.itemId});
    if (!q.next())
        return {ErrorCode::SaveFailed, {}, u"barang tidak ada"_s};
    const Rupiah lastCost = q.i64(0);
    if (const auto in = applyMove(db, clock, {request.itemId, MoveKind::Return, request.qty, request.value, request.saleId}, actor); !in.ok())
        return in.error();
    const auto out = applyMove(db, clock,
                               {request.itemId, MoveKind::Correction, -request.qty, request.value, request.saleId, int(CorrectionReason::Damaged), request.note},
                               actor);
    if (!out.ok())
        return out.error();
    const Query kept(db, u"UPDATE items SET last_unit_cost = ? WHERE id = ?"_s, {lastCost, request.itemId});
    if (!kept.ok())
        return {ErrorCode::SaveFailed, {}, kept.error()};
    return {};
}

Result<void> rememberCost(Database &db, qint64 itemId, Rupiah unitCost)
{
    const Query saved(db, u"UPDATE items SET last_unit_cost = ?, has_cost = 1 WHERE id = ? AND stock_qty = 0 AND has_cost = 0"_s, {unitCost, itemId});
    if (!saved.ok() || saved.changed() != 1)
        return {ErrorCode::SaveFailed, {}, saved.error()};
    return {};
}

Result<Milli> StockService::baseQty(qint64 itemId, qint64 unitId, Milli qty) const
{
    Query q(m_db, u"SELECT i.name, i.kind, i.archived, u.factor, u.is_base FROM items i"
                  " JOIN item_units u ON u.item_id = i.id WHERE i.id = ? AND u.id = ? AND u.active = 1"_s,
            {itemId, unitId});
    if (!q.next())
        return {ErrorCode::SaveFailed, {}, u"satuan tidak ada"_s};
    if (q.flag(2))
        return {ErrorCode::ItemArchived, {q.text(0)}};
    const bool whole = SellKind(q.i32(1)) == SellKind::Count || !q.flag(4);
    if (qty <= 0 || qty > kMaxQty || (whole && qty % 1000 != 0))
        return ErrorCode::InvalidQty;
    return mulDivRound(qty, q.i64(3), 1000);
}

std::optional<ReceivePreview> StockService::previewReceive(qint64 itemId, qint64 unitId, Milli qty, Rupiah totalCost) const
{
    const auto added = baseQty(itemId, unitId, qty);
    Query q(m_db, u"SELECT stock_qty, stock_value, last_unit_cost, has_cost FROM items WHERE id = ?"_s, {itemId});
    if (!added.ok() || totalCost < 0 || !plausibleCost(totalCost, added.value()) || !q.next())
        return {};
    StockState state{q.i64(0), q.i64(1), q.i64(2), q.flag(3)};
    putStock(state, added.value(), totalCost);
    return ReceivePreview{state.qty, averageCost(state)};
}

Result<void> StockService::receive(qint64 itemId, qint64 unitId, Milli qty, Rupiah totalCost, const Actor &actor)
{
    if (!m_auth.allowed(actor))
        return ErrorCode::NeedsOwner;
    const auto added = baseQty(itemId, unitId, qty);
    if (!added.ok())
        return added.error();
    if (totalCost < 0)
        return ErrorCode::CostRequired;
    if (!plausibleCost(totalCost, added.value()))
        return ErrorCode::CostTooHigh;

    Transaction transaction(m_db);
    const auto moved = applyMove(m_db, m_clock, {itemId, MoveKind::In, added.value(), totalCost}, actor);
    if (!moved.ok())
        return moved.error();
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return {};
}

Result<void> StockService::correctTo(qint64 itemId, Milli actual, CorrectionReason reason, const QString &note,
                                     std::optional<Rupiah> unitCost, const Actor &actor)
{
    if (!m_auth.allowed(actor))
        return ErrorCode::NeedsOwner;
    Query q(m_db, u"SELECT kind, stock_qty, stock_value, last_unit_cost, has_cost FROM items WHERE id = ?"_s, {itemId});
    if (!q.next())
        return {ErrorCode::SaveFailed, {}, u"barang tidak ada"_s};
    if (actual < 0 || actual > kMaxQty || (SellKind(q.i32(0)) == SellKind::Count && actual % 1000 != 0))
        return ErrorCode::InvalidQty;
    if (reason == CorrectionReason::Other && note.simplified().isEmpty())
        return ErrorCode::NoteRequired;
    const StockState state{q.i64(1), q.i64(2), q.i64(3), q.flag(4)};
    const Milli difference = actual - state.qty;
    if (difference == 0)
        return ErrorCode::NothingToChange;

    MoveRequest request{itemId, MoveKind::Correction, difference};
    request.reason = int(reason);
    request.note = note.simplified();
    if (difference > 0) {
        if (state.hasCost)
            request.value = valueOfIncrease(state, difference);
        else if (unitCost && *unitCost > kMaxPrice)
            return ErrorCode::CostTooHigh;
        else if (unitCost && *unitCost >= 0)
            request.value = mulDivRound(*unitCost, difference, 1000);
        else
            return ErrorCode::CostRequired;
    }
    Transaction transaction(m_db);
    if (const auto moved = applyMove(m_db, m_clock, request, actor); !moved.ok())
        return moved.error();
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return {};
}

QList<StockMove> StockService::history(const MoveFilter &filter, int limit, int offset) const
{
#define KS_MOVES                                                                                                       \
    u"SELECT m.id, m.item_id, i.name, m.at, m.kind, m.qty, m.value, m.balance_qty, b.name, s.number, m.reason, m.note," \
    u" u.name, a.name, s.day FROM stock_moves m JOIN items i ON i.id = m.item_id"                                             \
    u" JOIN item_units b ON b.item_id = i.id AND b.is_base = 1 JOIN users u ON u.id = m.user_id"                       \
    u" LEFT JOIN users a ON a.id = m.approved_by LEFT JOIN sales s ON s.id = m.sale_id"
#define KS_MOVES_WHERE u" AND (? = -1 OR m.kind = ?) AND (? = '' OR m.day >= ?) AND (? = '' OR m.day <= ?)"             \
                       u" AND (? = '' OR instr(i.name_key, ?) > 0)"                                                    \
                       u" ORDER BY m.id DESC LIMIT ? OFFSET ?"
    const int kind = filter.kind ? int(*filter.kind) : -1;
    const auto text = nameKey(filter.text);
    QVariantList values{kind, kind, filter.fromDay, filter.fromDay, filter.toDay, filter.toDay, text, text, limit, offset};
    if (filter.itemId)
        values.prepend(*filter.itemId);
    Query q = filter.itemId ? Query(m_db, KS_MOVES u" WHERE m.item_id = ?" KS_MOVES_WHERE ""_s, values)
                            : Query(m_db, KS_MOVES u" WHERE 1 = 1" KS_MOVES_WHERE ""_s, values);
#undef KS_MOVES
#undef KS_MOVES_WHERE

    QList<StockMove> list;
    while (q.next()) {
        StockMove m;
        m.id = q.i64(0);
        m.itemId = q.i64(1);
        m.itemName = q.text(2);
        m.at = fromStored(q.i64(3));
        m.kind = MoveKind(q.i32(4));
        m.qty = q.i64(5);
        m.value = q.i64(6);
        m.balance = q.i64(7);
        m.unitName = q.text(8);
        if (!q.isNull(9))
            m.saleNumber = q.i32(9);
        if (!q.isNull(10))
            m.reason = CorrectionReason(q.i32(10));
        m.note = q.text(11);
        m.userName = q.text(12);
        m.approvedByName = q.text(13);
        m.saleDay = QDate::fromString(q.text(14), Qt::ISODate);
        list << m;
    }
    return list;
}

} // namespace ks
