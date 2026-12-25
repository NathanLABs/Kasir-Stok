#include "core/sales.h"

#include "core/auth.h"
#include "core/customers.h"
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
    Query q(m_db, u"SELECT s.id, s.number, s.day, s.total, sum(p.change), sum(CASE p.method WHEN 3 THEN p.amount ELSE 0 END)"
                  " FROM sales s JOIN payments p ON p.sale_id = s.id WHERE s.token = ? GROUP BY s.id"_s,
            {token});
    if (!q.next())
        return {};
    return SaleResult{q.i64(0), q.i32(1), q.text(2), q.i64(3), q.i64(4), q.i64(5)};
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

    const bool onCredit = payment.method == PayMethod::Debt;
    if (onCredit && !payment.customerId)
        return ErrorCode::CustomerRequired;
    if (onCredit && payment.tendered < 0)
        return ErrorCode::AmountRequired;
    if (onCredit && payment.tendered >= priced.total)
        return ErrorCode::NothingOwed;
    const Rupiah tendered = payment.method == PayMethod::Cash || onCredit ? payment.tendered : priced.total;
    if (!onCredit && tendered < priced.total)
        return {ErrorCode::TenderedTooLow, {formatRupiah(priced.total - tendered)}};

    SaleResult result;
    result.total = priced.total;
    result.change = onCredit ? 0 : tendered - priced.total;
    result.debt = onCredit ? priced.total - tendered : 0;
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

    // Kasbon yang dibayar sebagian dulu punya dua baris: tunai, lalu sisanya kasbon.
    const Rupiah inCash = payment.method == PayMethod::Cash ? priced.total : onCredit ? tendered : 0;
    const auto pay = [&](PayMethod method, Rupiah amount, Rupiah given, Rupiah change) {
        return Query(m_db, u"INSERT INTO payments(sale_id, method, amount, tendered, change) VALUES (?, ?, ?, ?, ?)"_s,
                     {result.saleId, int(method), amount, given, change});
    };
    if (onCredit && inCash > 0) {
        if (const auto down = pay(PayMethod::Cash, inCash, inCash, 0); !down.ok())
            return {ErrorCode::SaveFailed, {}, down.error()};
    }
    const auto paid = onCredit ? pay(PayMethod::Debt, result.debt, result.debt, 0) : pay(payment.method, priced.total, tendered, result.change);
    if (!paid.ok())
        return {ErrorCode::SaveFailed, {}, paid.error()};
    if (const auto kept = applyCash(m_db, m_clock, {CashKind::Sale, inCash, result.saleId}, actor); !kept.ok())
        return kept.error();
    if (onCredit) {
        if (const auto owed = applyDebt(m_db, m_clock, {*payment.customerId, DebtKind::Sale, result.debt, result.saleId}, actor); !owed.ok())
            return owed.error();
    }
    const Query cleared(m_db, u"DELETE FROM drafts WHERE token = ?"_s, {cart.token});
    if (!cleared.ok() || !transaction.commit())
        return {ErrorCode::SaveFailed, {}, cleared.error()};
    return result;
}

struct SaleService::VoidPlan
{
    Refund refund;
    std::optional<qint64> customerId; // hanya untuk kasbon
    DebtSplit split;
};

Result<SaleService::VoidPlan> SaleService::planVoid(qint64 saleId, PayMethod refund) const
{
    Query sale(m_db, u"SELECT s.total, (SELECT max(method) FROM payments WHERE sale_id = s.id),"
                     " EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id),"
                     " (SELECT customer_id FROM debt_entries WHERE sale_id = s.id AND kind = 0),"
                     " EXISTS (SELECT 1 FROM returns r WHERE r.sale_id = s.id) FROM sales s WHERE s.id = ?"_s,
               {saleId});
    if (!sale.next())
        return {ErrorCode::SaveFailed, {}, u"transaksi tidak ada"_s};
    if (sale.flag(2))
        return ErrorCode::AlreadyVoided;
    if (sale.flag(4))
        return ErrorCode::HasReturns;
    const Rupiah total = sale.i64(0);
    const auto paid = PayMethod(sale.i32(1));
    const bool electronic = paid == PayMethod::Qris || paid == PayMethod::Transfer;
    if (refund != PayMethod::Cash && !(refund == PayMethod::Transfer && electronic))
        return ErrorCode::InvalidRefund;

    VoidPlan plan;
    plan.customerId = sale.maybe(3);
    if (plan.customerId) {
        plan.split = splitDebt(m_db, *plan.customerId, saleId, total);
        plan.refund = {plan.split.debt, plan.split.forgiven, plan.split.installments + plan.split.down, 0};
    } else {
        (refund == PayMethod::Cash ? plan.refund.cash : plan.refund.transfer) = total;
    }
    return plan;
}

Result<Refund> SaleService::voidPreview(qint64 saleId, PayMethod refund) const
{
    const auto plan = planVoid(saleId, refund);
    return plan.ok() ? Result<Refund>(plan.value().refund) : plan.error();
}

Result<void> SaleService::voidSale(qint64 saleId, VoidReason reason, const QString &note, PayMethod refund, const Actor &actor)
{
    if (!m_auth.allowed(actor))
        return ErrorCode::NeedsOwner;
    if (reason == VoidReason::Other && note.simplified().isEmpty())
        return ErrorCode::NoteRequired;

    Transaction transaction(m_db);
    const auto plan = planVoid(saleId, refund);
    if (!plan.ok())
        return plan.error();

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
    if (const auto &[money, customerId, split] = plan.value(); customerId) {
        if (auto owed = applyDebtSplit(m_db, m_clock, split, *customerId, saleId, {}, DebtKind::Void, actor); !owed.ok())
            return owed;
    }
    if (auto given = applyCash(m_db, m_clock, {CashKind::Void, -plan.value().refund.cash, saleId}, actor); !given.ok())
        return given;
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return {};
}

QList<SaleRow> SaleService::list(const QString &day, const QString &text) const
{
    const auto wanted = text.simplified().toLower();
    QList<SaleRow> rows;
    Query q(m_db, u"SELECT s.id, s.number, s.created_at, (SELECT max(method) FROM payments WHERE sale_id = s.id), s.total,"
                  " EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id),"
                  " (SELECT group_concat(item_name, ', ') FROM (SELECT item_name FROM sale_lines WHERE sale_id = s.id"
                  " ORDER BY position)),"
                  " (SELECT c.name FROM debt_entries d JOIN customers c ON c.id = d.customer_id WHERE d.sale_id = s.id AND d.kind = 0),"
                  " (SELECT coalesce(sum(total), 0) FROM returns WHERE sale_id = s.id)"
                  " FROM sales s WHERE s.day = ? ORDER BY s.number DESC"_s,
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
        row.customer = q.text(7);
        row.returned = q.i64(8);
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
    Query q(m_db, u"SELECT s.number, s.created_at, u.name, s.subtotal, s.discount, s.total,"
                  " (SELECT c.name FROM debt_entries d JOIN customers c ON c.id = d.customer_id WHERE d.sale_id = s.id AND d.kind = 0),"
                  " v.at, v.reason, v.note, w.name, o.name FROM sales s JOIN users u ON u.id = s.user_id LEFT JOIN voids v ON v.sale_id = s.id"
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
    r.customer = q.text(6);
    if (!q.isNull(7)) {
        r.voidedAt = fromStored(q.i64(7));
        r.voidReason = VoidReason(q.i32(8));
        r.voidNote = q.text(9);
        r.voidedBy = q.text(10);
        r.voidAllowedBy = q.text(11);
    }
    Query paid(m_db, u"SELECT method, amount, tendered, change FROM payments WHERE sale_id = ? ORDER BY method"_s, {saleId});
    while (paid.next()) {
        r.method = PayMethod(paid.i32(0));
        if (r.method == PayMethod::Debt) {
            r.debt = paid.i64(1);
        } else {
            r.tendered = paid.i64(2);
            r.change = paid.i64(3);
        }
    }
    Query lines(m_db, u"SELECT item_name, unit_name, qty, unit_price, amount FROM sale_lines WHERE sale_id = ?"
                      " ORDER BY position"_s,
                {saleId});
    while (lines.next())
        r.lines << ReceiptLine{lines.text(0), lines.text(1), lines.i64(2), lines.i64(3), lines.i64(4)};
    Query back(m_db, u"SELECT t.id, t.at, u.name, a.name, t.reason, t.note, t.total FROM returns t JOIN users u ON u.id = t.user_id"
                     " JOIN users a ON a.id = t.approved_by WHERE t.sale_id = ? ORDER BY t.id"_s,
               {saleId});
    while (back.next()) {
        ReceiptReturn one{fromStored(back.i64(1)), back.text(2), back.text(3), ReturnReason(back.i32(4)), back.text(5), back.i64(6), {}};
        Query part(m_db, u"SELECT l.item_name, b.name, r.base_qty, r.amount FROM return_lines r JOIN sale_lines l ON l.id = r.sale_line_id"
                         " JOIN item_units b ON b.item_id = l.item_id AND b.is_base = 1 WHERE r.return_id = ? ORDER BY l.position"_s,
                   {back.i64(0)});
        while (part.next())
            one.lines << ReceiptLine{part.text(0), part.text(1), part.i64(2), 0, part.i64(3)};
        r.returns << one;
    }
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
