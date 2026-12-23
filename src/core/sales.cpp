#include "core/sales.h"

#include "core/auth.h"
#include "core/pricing.h"
#include "core/settings.h"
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
    for (const auto &p : priced.lines) {
        if (!p.available)
            return {ErrorCode::ItemArchived, {p.itemName}};
        if (!isValidQty(p))
            return ErrorCode::InvalidQty;
        if (!p.enoughStock)
            return {ErrorCode::OutOfStock, {p.itemName, formatQty(p.stockQty) + u' ' + p.baseUnitName}};
    }
    if (priced.discount < 0 || priced.discount > priced.subtotal)
        return ErrorCode::DiscountTooLarge;
    const bool bigDiscount = priced.discount > m_settings.cashier().discountLimit && !m_auth.allowed({actor.userId});
    if (bigDiscount && !m_auth.allowed({actor.userId, cart.discountApprovedBy}))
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
    const Query cleared(m_db, u"DELETE FROM drafts WHERE token = ?"_s, {cart.token});
    if (!cleared.ok() || !transaction.commit())
        return {ErrorCode::SaveFailed, {}, cleared.error()};
    return result;
}

} // namespace ks
