#include "core/drafts.h"

#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kFormat = 1;

QString toJson(const Cart &cart)
{
    QJsonArray lines;
    for (const auto &line : cart.lines)
        lines << QJsonObject{{u"item"_s, line.itemId}, {u"unit"_s, line.unitId}, {u"qty"_s, line.qty}};
    QJsonObject root{{u"v"_s, kFormat}, {u"lines"_s, lines}, {u"discount"_s, cart.discount}};
    if (cart.discountApprovedBy) {
        root[u"approved"_s] = *cart.discountApprovedBy;
        root[u"approvedFor"_s] = cart.discountApprovedFor;
    }
    return QString::fromUtf8(QJsonDocument(root).toJson(QJsonDocument::Compact));
}

// Kosong kalau isinya rusak atau berasal dari versi yang tidak dikenal.
std::optional<Cart> fromJson(const QString &token, const QString &label, const QString &payload)
{
    const auto root = QJsonDocument::fromJson(payload.toUtf8()).object();
    if (root[u"v"_s].toInt() != kFormat)
        return {};
    Cart cart;
    cart.token = token;
    cart.label = label;
    cart.discount = qMax<Rupiah>(0, root[u"discount"_s].toInteger());
    if (const auto approved = root[u"approved"_s], amount = root[u"approvedFor"_s]; approved.isDouble() && amount.isDouble()) {
        cart.discountApprovedBy = approved.toInteger();
        cart.discountApprovedFor = amount.toInteger();
    }
    for (const auto &value : root[u"lines"_s].toArray()) {
        const auto o = value.toObject();
        const CartLine line{o[u"item"_s].toInteger(), o[u"unit"_s].toInteger(), o[u"qty"_s].toInteger()};
        if (line.itemId <= 0 || line.unitId <= 0 || line.qty <= 0)
            return {};
        cart.lines << line;
    }
    if (cart.lines.isEmpty())
        return {};
    return cart;
}

} // namespace

Result<void> DraftService::store(const Cart &cart, bool held)
{
    const Query q(m_db, u"INSERT INTO drafts(token, held, label, payload, updated_at) VALUES (?, ?, ?, ?, ?)"
                        " ON CONFLICT(token) DO UPDATE SET held = excluded.held, label = excluded.label,"
                        " payload = excluded.payload, updated_at = excluded.updated_at"_s,
                  {cart.token, held, cart.label, toJson(cart), toStored(m_clock.now())});
    if (!q.ok())
        return {ErrorCode::SaveFailed, {}, q.error()};
    return {};
}

Result<void> DraftService::saveActive(const Cart &cart)
{
    if (cart.lines.isEmpty())
        return clearActive();
    Transaction transaction(m_db);
    const Query others(m_db, u"DELETE FROM drafts WHERE held = 0 AND token <> ?"_s, {cart.token});
    if (!others.ok())
        return {ErrorCode::SaveFailed, {}, others.error()};
    if (auto stored = store(cart, false); !stored.ok())
        return stored;
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return {};
}

std::optional<Cart> DraftService::loadActive()
{
    Query q(m_db, u"SELECT token, label, payload FROM drafts WHERE held = 0"_s);
    if (!q.next())
        return {};
    auto cart = fromJson(q.text(0), q.text(1), q.text(2));
    if (!cart)
        Query(m_db, u"DELETE FROM drafts WHERE held = 0"_s);
    return cart;
}

Result<void> DraftService::clearActive()
{
    const Query q(m_db, u"DELETE FROM drafts WHERE held = 0"_s);
    if (!q.ok())
        return {ErrorCode::SaveFailed, {}, q.error()};
    return {};
}

Result<void> DraftService::hold(const Cart &cart, const QString &label)
{
    if (cart.lines.isEmpty())
        return ErrorCode::EmptyCart;
    Cart waiting = cart;
    waiting.label = label.simplified();
    return store(waiting, true);
}

QList<HeldCart> DraftService::held()
{
    QList<HeldCart> list;
    QStringList broken;
    {
        Query q(m_db, u"SELECT token, label, payload, updated_at FROM drafts WHERE held = 1 ORDER BY updated_at DESC, id DESC"_s);
        while (q.next()) {
            if (auto cart = fromJson(q.text(0), q.text(1), q.text(2)))
                list << HeldCart{std::move(*cart), fromStored(q.i64(3))};
            else
                broken << q.text(0);
        }
    }
    for (const auto &token : broken)
        Query(m_db, u"DELETE FROM drafts WHERE token = ?"_s, {token});
    return list;
}

std::optional<Cart> DraftService::resume(const QString &token)
{
    std::optional<Cart> cart;
    {
        Query q(m_db, u"SELECT label, payload FROM drafts WHERE held = 1 AND token = ?"_s, {token});
        if (q.next())
            cart = fromJson(token, q.text(0), q.text(1));
    }
    if (!cart)
        return {};
    Transaction transaction(m_db);
    const bool good = Query(m_db, u"UPDATE drafts SET held = 1, updated_at = ? WHERE held = 0"_s, {toStored(m_clock.now())}).ok()
        && Query(m_db, u"UPDATE drafts SET held = 0 WHERE token = ?"_s, {token}).ok();
    if (!good || !transaction.commit())
        return {};
    return cart;
}

Result<void> DraftService::discard(const QString &token)
{
    const Query q(m_db, u"DELETE FROM drafts WHERE token = ?"_s, {token});
    if (!q.ok())
        return {ErrorCode::SaveFailed, {}, q.error()};
    return {};
}

} // namespace ks
