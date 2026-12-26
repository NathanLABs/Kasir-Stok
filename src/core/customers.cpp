#include "core/customers.h"

#include "core/audit.h"
#include "core/auth.h"
#include "core/catalog.h"
#include "core/shifts.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

bool startsWord(const QString &key, const QString &word)
{
    for (auto i = key.indexOf(word); i >= 0; i = key.indexOf(word, i + 1)) {
        if (i == 0 || !key[i - 1].isLetterOrNumber())
            return true;
    }
    return false;
}

} // namespace

bool isCloseMatch(const Customer &customer, const QString &text)
{
    const auto words = nameKey(text).split(u' ', Qt::SkipEmptyParts);
    const auto key = nameKey(customer.name), phone = nameKey(customer.phone);
    return std::all_of(words.begin(), words.end(), [&](const QString &word) { return startsWord(key, word) || (word.size() >= 4 && phone.contains(word)); });
}

Rupiah debtOf(const Database &db, qint64 customerId)
{
    Query q(db, u"SELECT coalesce(sum(amount), 0) FROM debt_entries WHERE customer_id = ?"_s, {customerId});
    return q.next() ? q.i64(0) : 0;
}

Result<void> applyDebt(Database &db, const Clock &clock, const DebtRequest &request, const Actor &actor)
{
    if (request.amount == 0)
        return {};
    if (const Rupiah debt = debtOf(db, request.customerId); debt + request.amount < 0)
        return {ErrorCode::InstallmentTooHigh, {formatRupiah(debt)}};
    const auto now = clock.now();
    const Query saved(db,
                      u"INSERT INTO debt_entries(customer_id, at, day, kind, amount, sale_id, return_id, method, note, user_id, approved_by)"
                      " VALUES (?, ?, ?, ?, ?, ?, ?, ?, ?, ?, ?)"_s,
                      {request.customerId, toStored(now), dayKey(now), int(request.kind), request.amount, orNull(request.saleId),
                       orNull(request.returnId), request.method ? QVariant(int(*request.method)) : QVariant(), request.note.simplified(),
                       actor.userId, orNull(actor.approvedBy)});
    if (!saved.ok())
        return {ErrorCode::SaveFailed, {}, saved.error()};
    return {};
}

QList<DebtItem> debtItems(const Database &db, qint64 customerId)
{
    QList<DebtItem> items;
    // mulai dari yang paling lama
    const auto settle = [&items](Rupiah amount, Rupiah DebtItem::*into, const DebtItem *except = nullptr) {
        for (auto &item : items) {
            if (&item == except)
                continue;
            const Rupiah part = std::min(item.open, amount);
            item.open -= part;
            item.*into += part;
            amount -= part;
        }
    };
    // koreksi turun: kasbon lama dari buku dulu, baru belanjanya
    const auto writeOff = [&](Rupiah amount) {
        for (auto &item : items) {
            const Rupiah part = item.saleId ? 0 : std::min(item.open, amount);
            item.open -= part;
            item.forgiven += part;
            amount -= part;
        }
        settle(amount, &DebtItem::forgiven);
    };
    // koreksi naik: yang pernah diikhlaskan ditagih lagi mulai dari yang terakhir, sisanya jadi kasbon lama
    const auto writeUp = [&items](Rupiah amount) {
        for (auto item = items.rbegin(); item != items.rend(); ++item) {
            const Rupiah part = item->saleId ? std::min(item->forgiven, amount) : 0;
            item->forgiven -= part;
            item->open += part;
            amount -= part;
        }
        if (amount > 0)
            items << DebtItem{{}, amount};
    };
    Query q(db, u"SELECT kind, amount, sale_id FROM debt_entries WHERE customer_id = ? ORDER BY id"_s, {customerId});
    while (q.next()) {
        const auto kind = DebtKind(q.i32(0));
        const Rupiah amount = q.i64(1);
        const auto saleId = q.maybe(2);
        const auto found = std::find_if(items.begin(), items.end(), [&](const DebtItem &item) { return saleId && item.saleId == saleId; });
        auto *own = found == items.end() ? nullptr : &*found;
        switch (kind) {
        case DebtKind::Sale:
            items << DebtItem{saleId, amount};
            break;
        case DebtKind::Installment:
            settle(-amount, &DebtItem::paid);
            break;
        case DebtKind::Correction:
            if (own) {
                own->forgiven -= amount;
                own->open += amount;
            } else if (amount < 0) {
                writeOff(-amount);
            } else {
                writeUp(amount);
            }
            break;
        case DebtKind::Refund:
            if (own) {
                own->paid -= amount;
                own->open += amount;
            }
            break;
        case DebtKind::Void:
        case DebtKind::Return:
            if (own) {
                const Rupiah part = std::min(own->open, -amount);
                own->open -= part;
                const Rupiah moved = -amount - part;
                own->paid -= moved;
                settle(moved, &DebtItem::paid, own);
            }
            break;
        }
    }
    return items;
}

DebtSplit splitDebt(const Database &db, qint64 customerId, qint64 saleId, Rupiah amount)
{
    DebtItem own;
    Rupiah others = 0;
    for (const auto &item : debtItems(db, customerId)) {
        if (item.saleId == saleId)
            own = item;
        else
            others += item.open;
    }
    DebtSplit split;
    const Rupiah open = std::min(amount, own.open);
    split.forgiven = std::min(amount - open, own.forgiven);
    const Rupiah moved = std::min({amount - open - split.forgiven, own.paid, others});
    split.debt = open + moved;
    split.installments = std::min(amount - split.debt - split.forgiven, own.paid - moved);
    split.down = amount - split.debt - split.forgiven - split.installments;
    return split;
}

Result<void> applyDebtSplit(Database &db, const Clock &clock, const DebtSplit &split, qint64 customerId, qint64 saleId,
                            std::optional<qint64> returnId, DebtKind kind, const Actor &actor)
{
    // yang menambah ditulis dulu supaya sisanya tidak sempat minus
    for (const auto &[part, amount] : {std::pair{DebtKind::Correction, split.forgiven}, std::pair{DebtKind::Refund, split.installments},
                                       std::pair{kind, -(split.debt + split.forgiven + split.installments)}}) {
        if (auto saved = applyDebt(db, clock, {customerId, part, amount, saleId, returnId}, actor); !saved.ok())
            return saved;
    }
    return {};
}

QList<Customer> CustomerService::list(const QString &text) const
{
    const auto words = nameKey(text).split(u' ', Qt::SkipEmptyParts);
    QList<Customer> list;
    Query q(m_db, u"SELECT c.id, c.name, c.phone, coalesce(sum(d.amount), 0), max(d.at) FROM customers c"
                  " LEFT JOIN debt_entries d ON d.customer_id = c.id GROUP BY c.id ORDER BY coalesce(sum(d.amount), 0) = 0, c.name_key"_s);
    while (q.next()) {
        const Customer c{q.i64(0), q.text(1), q.text(2), q.i64(3), q.isNull(4) ? std::nullopt : std::optional(fromStored(q.i64(4)))};
        const auto key = nameKey(c.name);
        const auto phone = nameKey(c.phone);
        if (std::all_of(words.begin(), words.end(), [&](const QString &word) { return key.contains(word) || phone.contains(word); }))
            list << c;
    }
    if (!words.isEmpty()) {
        const auto wanted = words.join(u' ');
        const auto distance = [&](const Customer &c) { return nameKey(c.name) == wanted ? 0 : isCloseMatch(c, text) ? 1 : 2; };
        std::stable_sort(list.begin(), list.end(), [&](const Customer &a, const Customer &b) { return distance(a) < distance(b); });
    }
    return list;
}

std::optional<Customer> CustomerService::customer(qint64 id) const
{
    Query q(m_db, u"SELECT c.id, c.name, c.phone, coalesce(sum(d.amount), 0), max(d.at) FROM customers c"
                  " LEFT JOIN debt_entries d ON d.customer_id = c.id WHERE c.id = ? GROUP BY c.id"_s,
            {id});
    if (!q.next())
        return {};
    return Customer{q.i64(0), q.text(1), q.text(2), q.i64(3), q.isNull(4) ? std::nullopt : std::optional(fromStored(q.i64(4)))};
}

Result<qint64> CustomerService::save(const Customer &draft, const Actor &actor)
{
    const auto name = draft.name.simplified();
    if (name.isEmpty())
        return ErrorCode::NameRequired;
    Transaction transaction(m_db);
    Query taken(m_db, u"SELECT name FROM customers WHERE name_key = ? AND id <> ?"_s, {nameKey(name), draft.id});
    if (taken.next())
        return {ErrorCode::NameTaken, {taken.text(0)}};
    const Query saved = draft.id
        ? Query(m_db, u"UPDATE customers SET name = ?, name_key = ?, phone = ? WHERE id = ?"_s,
                {name, nameKey(name), draft.phone.simplified(), draft.id})
        : Query(m_db, u"INSERT INTO customers(name, name_key, phone, created_at) VALUES (?, ?, ?, ?)"_s,
                {name, nameKey(name), draft.phone.simplified(), toStored(m_clock.now())});
    if (!saved.ok() || (draft.id && saved.changed() != 1))
        return {ErrorCode::SaveFailed, {}, saved.error()};
    const qint64 id = draft.id ? draft.id : saved.lastId();
    if (!audit(m_db, m_clock, actor, u"customer.save"_s, {{u"customer"_s, id}}) || !transaction.commit())
        return ErrorCode::SaveFailed;
    return id;
}

Result<Rupiah> CustomerService::payInstallment(qint64 id, Rupiah amount, PayMethod method, const Actor &actor)
{
    if (amount <= 0)
        return ErrorCode::AmountRequired;
    if (amount > kMaxPrice)
        return ErrorCode::AmountTooHigh;
    if (method == PayMethod::Debt)
        return ErrorCode::InvalidRefund;
    Transaction transaction(m_db);
    if (const auto paid = applyDebt(m_db, m_clock, {id, DebtKind::Installment, -amount, {}, {}, method}, actor); !paid.ok())
        return paid.error();
    if (method == PayMethod::Cash) {
        if (const auto kept = applyCash(m_db, m_clock, {CashKind::Installment, amount, {}, {}, id}, actor); !kept.ok())
            return kept.error();
    }
    const Rupiah left = debtOf(m_db, id);
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return left;
}

Result<void> CustomerService::correctDebt(qint64 id, Rupiah actual, const QString &note, const Actor &actor)
{
    if (!m_auth.allowed(actor))
        return ErrorCode::NeedsOwner;
    if (actual < 0)
        return ErrorCode::AmountRequired;
    if (actual > kMaxPrice)
        return ErrorCode::AmountTooHigh;
    if (note.simplified().isEmpty())
        return ErrorCode::NoteRequired;
    Transaction transaction(m_db);
    const Rupiah debt = debtOf(m_db, id);
    if (actual == debt)
        return ErrorCode::NothingToChange;
    if (auto changed = applyDebt(m_db, m_clock, {id, DebtKind::Correction, actual - debt, {}, {}, {}, note}, actor); !changed.ok())
        return changed;
    if (!audit(m_db, m_clock, actor, u"debt.correct"_s, {{u"customer"_s, id}, {u"from"_s, debt}, {u"to"_s, actual}}) || !transaction.commit())
        return ErrorCode::SaveFailed;
    return {};
}

QList<DebtEntry> CustomerService::entries(qint64 id, int limit, int offset) const
{
    QList<DebtEntry> list;
    Query q(m_db, u"SELECT d.id, d.at, d.kind, d.amount, s.number, s.day, d.method, d.note, u.name, a.name FROM debt_entries d"
                  " JOIN users u ON u.id = d.user_id LEFT JOIN users a ON a.id = d.approved_by LEFT JOIN sales s ON s.id = d.sale_id"
                  " WHERE d.customer_id = ? ORDER BY d.id DESC LIMIT ? OFFSET ?"_s,
            {id, limit, offset});
    while (q.next()) {
        DebtEntry e;
        e.id = q.i64(0);
        e.at = fromStored(q.i64(1));
        e.kind = DebtKind(q.i32(2));
        e.amount = q.i64(3);
        if (!q.isNull(4))
            e.saleNumber = q.i32(4);
        e.saleDay = q.text(5);
        if (!q.isNull(6))
            e.method = PayMethod(q.i32(6));
        e.note = q.text(7);
        e.userName = q.text(8);
        e.approvedByName = q.text(9);
        list << e;
    }
    return list;
}

} // namespace ks
