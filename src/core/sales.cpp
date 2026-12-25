#include "core/sales.h"

#include "core/auth.h"
#include "core/pricing.h"
#include "core/settings.h"
#include "core/shifts.h"
#include "core/stock.h"

#include <QHash>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr qint64 kClockTolerance = 10 * 60 * 1000;

// Barang hitungan dan semua kemasan dijual utuh.
bool isValidQty(const PricedLine &line)
{
    const bool whole = line.kind == SellKind::Count || !line.isBase;
    return line.line.qty > 0 && line.line.qty <= kMaxQty && (!whole || line.line.qty % 1000 == 0);
}

} // namespace

Cart Cart::fresh()
{
    Cart cart;
    cart.token = QUuid::createUuid().toString(QUuid::WithoutBraces);
    return cart;
}

PricedCart SaleService::price(const Cart &cart) const
{
    PricedCart priced;
    const Rupiah step = m_settings.cashier().weighStep;
    QHash<qint64, Milli> wanted;
    for (const auto &line : cart.lines) {
        PricedLine p;
        p.line = line;
        Query q(m_db, u"SELECT i.name, i.kind, i.archived, i.stock_qty, u.name, u.factor, u.is_base, u.price, u.active, b.name"
                      " FROM items i JOIN item_units u ON u.item_id = i.id AND u.id = ?"
                      " JOIN item_units b ON b.item_id = i.id AND b.is_base = 1 WHERE i.id = ?"_s,
                {line.unitId, line.itemId});
        if (q.next()) {
            p.itemName = q.text(0);
            p.kind = SellKind(q.i32(1));
            p.stockQty = q.i64(3);
            p.unitName = q.text(4);
            p.factor = q.i64(5);
            p.isBase = q.flag(6);
            p.unitPrice = q.i64(7);
            p.available = !q.flag(2) && q.flag(8);
            p.baseUnitName = q.text(9);
            if (isValidQty(p)) {
                p.baseQty = mulDivRound(line.qty, p.factor, 1000);
                p.amount = lineTotal(p.unitPrice, line.qty, p.kind != SellKind::Count && p.isBase ? step : 0);
            }
        }
        wanted[line.itemId] += p.baseQty;
        priced.subtotal += p.amount;
        priced.lines << p;
    }
    for (auto &p : priced.lines)
        p.enoughStock = wanted.value(p.line.itemId) <= p.stockQty;
    priced.discount = cart.discount;
    priced.total = priced.subtotal - priced.discount;
    return priced;
}

Result<void> SaleService::checkQty(const Cart &cart, qint64 itemId) const
{
    for (const auto &p : price(cart).lines) {
        if (p.line.itemId == itemId && !p.enoughStock)
            return {ErrorCode::OutOfStock, {p.itemName, formatQty(p.stockQty) + u' ' + p.baseUnitName}};
    }
    return {};
}

std::optional<SaleResult> SaleService::findByToken(const QString &token) const
{
    Query q(m_db, u"SELECT s.id, s.number, s.day, s.total, p.change FROM sales s JOIN payments p ON p.sale_id = s.id"
                  " WHERE s.token = ?"_s,
            {token});
    if (!q.next())
        return {};
    return SaleResult{q.i64(0), q.i32(1), q.text(2), q.i64(3), q.i64(4)};
}

Result<void> SaleService::checkClock(const SaleOptions &options, const Actor &actor) const
{
    // Dibandingkan dengan transaksi yang terakhir dicatat, bukan yang jamnya paling besar. Jadi setelah
    // Pemilik mengizinkan sekali, penjualan berikutnya berjalan biasa dengan jam yang baru.
    Query q(m_db, u"SELECT created_at FROM sales ORDER BY id DESC LIMIT 1"_s);
    if (q.next() && toStored(m_clock.now()) < q.i64(0) - kClockTolerance
        && !(options.clockApproved && m_auth.allowed(actor)))
        return ErrorCode::ClockBehind;
    return {};
}

QString receiptNumber(int number)
{
    return u"%1"_s.arg(number, 4, 10, u'0');
}

Result<void> SaleService::check(const PricedCart &priced)
{
    for (const auto &p : priced.lines) {
        if (!p.available)
            return {ErrorCode::ItemArchived, {p.itemName}};
        if (!isValidQty(p))
            return ErrorCode::InvalidQty;
        if (!p.enoughStock)
            return {ErrorCode::OutOfStock, {p.itemName, formatQty(p.stockQty) + u' ' + p.baseUnitName}};
    }
    return {};
}

Result<SaleResult> SaleService::finalize(const Cart &cart, const PaymentInput &payment, const SaleOptions &options,
                                         const Actor &actor)
{
    Transaction transaction(m_db);
    if (!transaction.active())
        return ErrorCode::SaveFailed;
    if (const auto done = findByToken(cart.token))
        return *done;
    if (cart.lines.isEmpty())
        return ErrorCode::EmptyCart;
    if (const auto clock = checkClock(options, actor); !clock.ok())
        return clock.error();

    const auto priced = price(cart);
    if (const auto ready = check(priced); !ready.ok())
        return ready.error();
    if (priced.discount < 0 || priced.discount > priced.subtotal)
        return ErrorCode::DiscountTooLarge;
    const bool bigDiscount = priced.discount > m_settings.cashier().discountLimit && !m_auth.allowed({actor.userId});
    const bool covered = priced.subtotal >= cart.discountApprovedFor;
    if (bigDiscount && !(covered && m_auth.allowed({actor.userId, cart.discountApprovedBy})))
        return ErrorCode::NeedsOwner;
    if (priced.total != options.expectedTotal)
        return ErrorCode::PriceChanged;

    if (payment.method == PayMethod::Debt)
        return {ErrorCode::SaveFailed, {}, u"kasbon belum tersedia"_s};
    const Rupiah tendered = payment.method == PayMethod::Cash ? payment.tendered : priced.total;
    if (tendered < priced.total)
        return {ErrorCode::TenderedTooLow, {formatRupiah(priced.total - tendered)}};

    SaleResult result;
    result.total = priced.total;
    result.change = tendered - priced.total;
    const auto now = m_clock.now();
    result.day = dayKey(now);
    Query last(m_db, u"SELECT coalesce(max(number), 0) FROM sales WHERE day = ?"_s, {result.day});
    if (!last.next())
        return {ErrorCode::SaveFailed, {}, last.error()};
    result.number = last.i32(0) + 1;

    const auto approved = bigDiscount ? cart.discountApprovedBy : actor.approvedBy;
    const Query sale(m_db,
                     u"INSERT INTO sales(token, day, number, created_at, user_id, approved_by, subtotal, discount, total)"
                     " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
                     {cart.token, result.day, result.number, toStored(now), actor.userId, orNull(approved),
                      priced.subtotal, priced.discount, priced.total});
    if (!sale.ok())
        return {ErrorCode::SaveFailed, {}, sale.error()};
    result.saleId = sale.lastId();

    std::vector<Rupiah> amounts;
    for (const auto &p : priced.lines)
        amounts.push_back(p.amount);
    const auto shares = allocateDiscount(priced.discount, amounts);
    for (qsizetype i = 0; i < priced.lines.size(); ++i) {
        const auto &p = priced.lines[i];
        const auto cost = applyMove(m_db, m_clock, {p.line.itemId, MoveKind::Sale, -p.baseQty, {}, result.saleId}, actor);
        if (!cost.ok())
            return cost.error();
        const Query line(m_db,
                         u"INSERT INTO sale_lines(sale_id, position, item_id, item_name, kind, unit_name, unit_factor, qty,"
                         " base_qty, unit_price, amount, discount_share, cost) VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
                         {result.saleId, int(i), p.line.itemId, p.itemName, int(p.kind), p.unitName,
                          p.factor, p.line.qty, p.baseQty, p.unitPrice, p.amount,
                          shares[size_t(i)], cost.value()});
        if (!line.ok())
            return {ErrorCode::SaveFailed, {}, line.error()};
    }

    const Query paid(m_db, u"INSERT INTO payments(sale_id, method, amount, tendered, change) VALUES (?, ?, ?, ?, ?)"_s,
                     {result.saleId, int(payment.method), priced.total, tendered, result.change});
    if (!paid.ok())
        return {ErrorCode::SaveFailed, {}, paid.error()};
    if (payment.method == PayMethod::Cash) {
        if (const auto kept = applyCash(m_db, m_clock, {CashKind::Sale, priced.total, result.saleId}, actor); !kept.ok())
            return kept.error();
    }
    const Query cleared(m_db, u"DELETE FROM drafts WHERE token = ?"_s, {cart.token});
    if (!cleared.ok() || !transaction.commit())
        return {ErrorCode::SaveFailed, {}, cleared.error()};
    return result;
}

Result<void> SaleService::voidSale(qint64 saleId, VoidReason reason, const QString &note, PayMethod refund, const Actor &actor)
{
    if (!m_auth.allowed(actor))
        return ErrorCode::NeedsOwner;
    if (reason == VoidReason::Other && note.simplified().isEmpty())
        return ErrorCode::NoteRequired;

    Transaction transaction(m_db);
    Query sale(m_db, u"SELECT p.method, EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id), s.total"
                     " FROM sales s JOIN payments p ON p.sale_id = s.id WHERE s.id = ?"_s,
               {saleId});
    if (!sale.next())
        return {ErrorCode::SaveFailed, {}, u"transaksi tidak ada"_s};
    if (sale.flag(1))
        return ErrorCode::AlreadyVoided;
    const auto paid = PayMethod(sale.i32(0));
    const Rupiah total = sale.i64(2);
    if (refund != PayMethod::Cash && (paid == PayMethod::Cash || refund != PayMethod::Transfer))
        return ErrorCode::InvalidRefund;

    const auto now = m_clock.now();
    // Kalau Pemilik sendiri yang membatalkan, dialah yang mengizinkan.
    const Query logged(m_db,
                       u"INSERT INTO voids(sale_id, at, day, user_id, approved_by, reason, note, refund_method)"
                       " VALUES (?, ?, ?, ?, ?, ?, ?, ?)"_s,
                       {saleId, toStored(now), dayKey(now), actor.userId, actor.approvedBy.value_or(actor.userId),
                        int(reason), note.simplified(), int(refund)});
    if (!logged.ok())
        return {ErrorCode::SaveFailed, {}, logged.error()};

    QList<std::tuple<qint64, Milli, Rupiah>> lines;
    Query q(m_db, u"SELECT item_id, base_qty, cost FROM sale_lines WHERE sale_id = ? ORDER BY position"_s, {saleId});
    while (q.next())
        lines << std::tuple{q.i64(0), q.i64(1), q.i64(2)};
    for (const auto &[itemId, qty, cost] : lines) {
        const auto moved = applyMove(m_db, m_clock, {itemId, MoveKind::Void, qty, cost, saleId}, actor);
        if (!moved.ok())
            return moved.error();
    }
    if (refund == PayMethod::Cash) {
        if (const auto given = applyCash(m_db, m_clock, {CashKind::Void, -total, saleId}, actor); !given.ok())
            return given.error();
    }
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return {};
}

QList<SaleRow> SaleService::list(const QString &day, const QString &text) const
{
    const auto wanted = text.simplified().toLower();
    QList<SaleRow> rows;
    Query q(m_db, u"SELECT s.id, s.number, s.created_at, p.method, s.total,"
                  " EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id),"
                  " (SELECT group_concat(item_name, ', ') FROM (SELECT item_name FROM sale_lines WHERE sale_id = s.id"
                  " ORDER BY position))"
                  " FROM sales s JOIN payments p ON p.sale_id = s.id WHERE s.day = ? ORDER BY s.number DESC"_s,
            {day});
    while (q.next()) {
        SaleRow row;
        row.id = q.i64(0);
        row.number = q.i32(1);
        row.at = fromStored(q.i64(2));
        row.method = PayMethod(q.i32(3));
        row.total = q.i64(4);
        row.voided = q.flag(5);
        row.items = q.text(6);
        // Nomor boleh diketik tanpa nol di depannya, atau belum selesai diketik.
        const bool byNumber = QString::number(row.number) == wanted || receiptNumber(row.number).startsWith(wanted);
        if (wanted.isEmpty() || byNumber || row.items.toLower().contains(wanted))
            rows << row;
    }
    return rows;
}

QDate SaleService::lastDay() const
{
    Query q(m_db, u"SELECT max(day) FROM sales"_s);
    return q.next() ? QDate::fromString(q.text(0), Qt::ISODate) : QDate();
}

std::optional<Receipt> SaleService::receipt(qint64 saleId) const
{
    Query q(m_db, u"SELECT s.number, s.created_at, u.name, s.subtotal, s.discount, s.total, p.method, p.tendered, p.change,"
                  " v.at, v.reason, v.note, w.name, o.name FROM sales s JOIN users u ON u.id = s.user_id"
                  " JOIN payments p ON p.sale_id = s.id LEFT JOIN voids v ON v.sale_id = s.id"
                  " LEFT JOIN users w ON w.id = v.user_id LEFT JOIN users o ON o.id = v.approved_by WHERE s.id = ?"_s,
            {saleId});
    if (!q.next())
        return {};
    Receipt r;
    r.shop = m_settings.shop();
    r.logo = m_settings.asset(AssetKey::Logo);
    r.saleId = saleId;
    r.number = q.i32(0);
    r.at = fromStored(q.i64(1));
    r.cashier = q.text(2);
    r.subtotal = q.i64(3);
    r.discount = q.i64(4);
    r.total = q.i64(5);
    r.method = PayMethod(q.i32(6));
    r.tendered = q.i64(7);
    r.change = q.i64(8);
    if (!q.isNull(9)) {
        r.voidedAt = fromStored(q.i64(9));
        r.voidReason = VoidReason(q.i32(10));
        r.voidNote = q.text(11);
        r.voidedBy = q.text(12);
        r.voidAllowedBy = q.text(13);
    }
    Query lines(m_db, u"SELECT item_name, unit_name, qty, unit_price, amount FROM sale_lines WHERE sale_id = ?"
                      " ORDER BY position"_s,
                {saleId});
    while (lines.next())
        r.lines << ReceiptLine{lines.text(0), lines.text(1), lines.i64(2), lines.i64(3), lines.i64(4)};
    return r;
}

DaySummary SaleService::daySummary(const QString &day) const
{
    Query q(m_db, u"SELECT count(*) - count(v.sale_id), coalesce(sum(CASE WHEN v.sale_id IS NULL THEN s.total END), 0),"
                  " count(v.sale_id) FROM sales s LEFT JOIN voids v ON v.sale_id = s.id WHERE s.day = ?"_s,
            {day});
    if (!q.next())
        return {};
    return {q.i32(0), q.i64(1), q.i32(2)};
}

} // namespace ks
