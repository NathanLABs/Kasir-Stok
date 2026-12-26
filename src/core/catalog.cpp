#include "core/catalog.h"

#include "core/audit.h"
#include "core/auth.h"
#include "core/costing.h"

#include <algorithm>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

#define KS_ITEM_COLUMNS                                                                                                \
    u"i.id, i.name, i.category_id, i.kind, i.stock_qty, i.stock_value, i.last_unit_cost, i.has_cost, i.low_qty,"       \
    u" i.archived, EXISTS (SELECT 1 FROM stock_moves m WHERE m.item_id = i.id)"

QString withoutSpaces(QString code)
{
    code.removeIf([](QChar c) { return c.isSpace(); });
    return code;
}

// UPC 12 angka = EAN 13 angka yang diawali nol
std::pair<QString, QString> barcodeForms(const QString &code)
{
    const QString plain = withoutSpaces(code);
    const bool digits = std::all_of(plain.begin(), plain.end(), [](QChar c) { return c >= u'0' && c <= u'9'; });
    if (digits && plain.size() == 12)
        return {plain, u'0' + plain};
    if (digits && plain.size() == 13 && plain.startsWith(u'0'))
        return {plain, plain.sliced(1)};
    return {plain, plain};
}

bool sameBarcode(const QString &a, const QString &b)
{
    const auto forms = barcodeForms(a);
    const auto other = withoutSpaces(b);
    return !other.isEmpty() && (other == forms.first || other == forms.second);
}

bool matches(const Item &item, const QStringList &words)
{
    const auto key = nameKey(item.name);
    return std::all_of(words.begin(), words.end(), [&](const QString &word) {
        return key.contains(word) || std::any_of(item.units.begin(), item.units.end(), [&](const ItemUnit &unit) {
                   return unit.barcode.toLower().contains(word);
               });
    });
}

} // namespace

QString nameKey(const QString &name)
{
    return name.simplified().toLower();
}

QString barcodeKey(const QString &code)
{
    const auto [form, other] = barcodeForms(code);
    return form.size() > other.size() ? form : other;
}

const ItemUnit *Item::unit(qint64 unitId) const
{
    for (const auto &u : units) {
        if (u.id == unitId)
            return &u;
    }
    return nullptr;
}

void CatalogService::seedCategories(const QStringList &names)
{
    for (int i = 0; i < names.size(); ++i)
        Query(m_db, u"INSERT OR IGNORE INTO categories(name, color, sort) VALUES (?, ?, ?)"_s, {names[i], i % 8, i});
}

QList<Category> CatalogService::categories() const
{
    QList<Category> list;
    Query q(m_db, u"SELECT id, name, color, sort FROM categories ORDER BY sort, name"_s);
    while (q.next())
        list << Category{q.i64(0), q.text(1), q.i32(2), q.i32(3)};
    return list;
}

Result<qint64> CatalogService::saveCategory(const Category &category, const Actor &actor)
{
    if (!m_auth.allowed(actor))
        return ErrorCode::NeedsOwner;
    const auto name = category.name.simplified();
    if (name.isEmpty())
        return ErrorCode::NameRequired;
    Query taken(m_db, u"SELECT 1 FROM categories WHERE name = ? AND id <> ?"_s, {name, category.id});
    if (taken.next())
        return {ErrorCode::NameTaken, {name}};
    const Query q = category.id == 0
        ? Query(m_db, u"INSERT INTO categories(name, color, sort) VALUES (?, ?, ?)"_s, {name, category.color, category.sort})
        : Query(m_db, u"UPDATE categories SET name = ?, color = ?, sort = ? WHERE id = ?"_s,
                {name, category.color, category.sort, category.id});
    if (!q.ok())
        return {ErrorCode::SaveFailed, {}, q.error()};
    return category.id == 0 ? q.lastId() : category.id;
}

Result<void> CatalogService::removeCategory(qint64 id, const Actor &actor)
{
    if (!m_auth.allowed(actor))
        return ErrorCode::NeedsOwner;
    Query used(m_db, u"SELECT count(*) FROM items WHERE category_id = ?"_s, {id});
    if (used.next() && used.i64(0) > 0)
        return {ErrorCode::CategoryInUse, {QString::number(used.i64(0))}};
    if (categories().size() <= 1)
        return ErrorCode::LastCategory;
    Query q(m_db, u"DELETE FROM categories WHERE id = ?"_s, {id});
    if (!q.ok())
        return {ErrorCode::SaveFailed, {}, q.error()};
    return {};
}

Item CatalogService::read(const Query &q) const
{
    Item item;
    item.id = q.i64(0);
    item.name = q.text(1);
    item.categoryId = q.i64(2);
    item.kind = SellKind(q.i32(3));
    item.averageCost = averageCost({q.i64(4), q.i64(5), q.i64(6), q.flag(7)});
    item.stockQty = q.i64(4);
    item.hasCost = q.flag(7);
    item.lowQty = q.i64(8);
    item.archived = q.flag(9);
    item.hasHistory = q.flag(10);
    Query units(m_db, u"SELECT id, name, factor, is_base, price, barcode FROM item_units"
                      " WHERE item_id = ? AND active = 1 ORDER BY is_base DESC, factor, id"_s,
                {item.id});
    while (units.next())
        item.units << ItemUnit{units.i64(0), units.text(1), units.i64(2), units.flag(3), units.i64(4), units.text(5)};
    return item;
}

std::optional<Item> CatalogService::item(qint64 id) const
{
    Query q(m_db, u"SELECT " KS_ITEM_COLUMNS u" FROM items i WHERE i.id = ?"_s, {id});
    if (!q.next())
        return {};
    return read(q);
}

std::optional<BarcodeHit> CatalogService::findBarcode(const QString &code) const
{
    const auto [form, other] = barcodeForms(code);
    if (form.isEmpty())
        return {};
    Query q(m_db, u"SELECT u.item_id, u.id, i.archived FROM item_units u JOIN items i ON i.id = u.item_id"
                  " WHERE u.active = 1 AND u.barcode IN (?, ?) ORDER BY i.archived, u.id DESC LIMIT 1"_s,
            {form, other});
    if (!q.next())
        return {};
    return BarcodeHit{q.i64(0), q.i64(1), q.flag(2)};
}

QList<Item> CatalogService::select(ItemFilter filter, std::optional<qint64> categoryId, const QString &text, int limit) const
{
    const auto words = nameKey(text).split(u' ', Qt::SkipEmptyParts);
    // instr() supaya % dan _ tidak jadi wildcard
    const auto longest = std::max_element(words.begin(), words.end(),
                                          [](const QString &a, const QString &b) { return a.size() < b.size(); });
    const QString word = longest == words.end() ? u""_s : *longest;
    Query q(m_db,
            u"SELECT " KS_ITEM_COLUMNS u" FROM items i"
            " WHERE i.archived = ?"
            " AND (? = 0 OR (i.low_qty > 0 AND i.stock_qty <= i.low_qty))"
            " AND (? = 0 OR i.stock_qty = 0)"
            " AND (? = 0 OR i.category_id = ?)"
            " AND (? = '' OR instr(i.name_key, ?) > 0 OR EXISTS (SELECT 1 FROM item_units u"
            " WHERE u.item_id = i.id AND u.active = 1 AND instr(lower(u.barcode), ?) > 0))"
            " ORDER BY i.name_key, i.id"_s,
            {filter == ItemFilter::Archived, filter == ItemFilter::Low, filter == ItemFilter::Out, categoryId.has_value(),
             categoryId.value_or(0), word, word, word});
    QList<Item> list;
    while (list.size() < limit && q.next()) {
        if (auto item = read(q); words.size() <= 1 || matches(item, words))
            list << std::move(item);
    }
    return list;
}

QList<Item> CatalogService::search(const QString &text, std::optional<qint64> categoryId, int limit) const
{
    return select(ItemFilter::All, categoryId, text, limit);
}

QList<Item> CatalogService::list(ItemFilter filter, const QString &text) const
{
    return select(filter, {}, text, std::numeric_limits<int>::max());
}

QList<Item> CatalogService::frequent(int limit) const
{
    Query q(m_db,
            u"SELECT " KS_ITEM_COLUMNS u" FROM items i LEFT JOIN ("
            "SELECT l.item_id AS item_id, count(DISTINCT l.sale_id) AS times FROM sales s"
            " JOIN sale_lines l ON l.sale_id = s.id"
            " WHERE s.day >= ? AND NOT EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id)"
            " GROUP BY l.item_id) f ON f.item_id = i.id"
            " WHERE i.archived = 0"
            " ORDER BY coalesce(f.times, 0) DESC,"
            " EXISTS (SELECT 1 FROM item_units u WHERE u.item_id = i.id AND u.active = 1 AND u.barcode IS NOT NULL),"
            " i.name_key, i.id LIMIT ?"_s,
            {dayKey(m_clock.now().addDays(-30)), limit});
    QList<Item> list;
    while (q.next())
        list << read(q);
    return list;
}

int CatalogService::lowCount() const
{
    Query q(m_db, u"SELECT count(*) FROM items WHERE archived = 0 AND low_qty > 0 AND stock_qty <= low_qty"_s);
    return q.next() ? q.i32(0) : 0;
}

Result<void> CatalogService::checkUnique(qint64 itemId, const QString &name, const QList<ItemUnit> &units) const
{
    Query taken(m_db, u"SELECT 1 FROM items WHERE archived = 0 AND name_key = ? AND id <> ?"_s, {nameKey(name), itemId});
    if (taken.next())
        return {ErrorCode::NameTaken, {name}};
    for (qsizetype i = 0; i < units.size(); ++i) {
        if (units[i].barcode.isEmpty())
            continue;
        for (qsizetype j = 0; j < i; ++j) {
            if (sameBarcode(units[i].barcode, units[j].barcode))
                return {ErrorCode::BarcodeTaken, {name}};
        }
        const auto [form, other] = barcodeForms(units[i].barcode);
        Query q(m_db, u"SELECT i.name FROM item_units u JOIN items i ON i.id = u.item_id"
                      " WHERE u.active = 1 AND i.archived = 0 AND u.item_id <> ? AND u.barcode IN (?, ?) LIMIT 1"_s,
                {itemId, form, other});
        if (q.next())
            return {ErrorCode::BarcodeTaken, {q.text(0)}};
    }
    return {};
}

Result<qint64> CatalogService::saveItem(const ItemDraft &draft, const Actor &actor)
{
    if (!m_auth.allowed(actor))
        return ErrorCode::NeedsOwner;

    const auto name = draft.name.simplified();
    if (name.isEmpty())
        return ErrorCode::NameRequired;
    if (draft.lowQty < 0 || draft.lowQty > kMaxQty)
        return ErrorCode::InvalidQty;

    QList<ItemUnit> units = draft.units;
    std::stable_partition(units.begin(), units.end(), [](const ItemUnit &u) { return u.isBase; });
    if (units.isEmpty() || !units.first().isBase || (units.size() > 1 && units[1].isBase))
        return ErrorCode::InvalidQty;
    units.first().factor = 1000;
    for (qsizetype i = 0; i < units.size(); ++i) {
        auto &unit = units[i];
        unit.name = unit.name.simplified();
        unit.barcode = withoutSpaces(unit.barcode);
        if (unit.name.isEmpty())
            return ErrorCode::NameRequired;
        for (qsizetype j = 0; j < i; ++j) {
            if (units[j].name.compare(unit.name, Qt::CaseInsensitive) == 0)
                return {ErrorCode::NameTaken, {unit.name}};
        }
        if (unit.price <= 0)
            return ErrorCode::PriceRequired;
        if (unit.price > kMaxPrice)
            return ErrorCode::PriceTooHigh;
        if (!unit.isBase) {
            const bool whole = unit.factor % 1000 == 0;
            if (unit.factor <= 0 || unit.factor == 1000 || unit.factor > kMaxQty
                || (draft.kind == SellKind::Count && (!whole || unit.factor < 1000)))
                return ErrorCode::InvalidQty;
        }
    }

    std::optional<Item> existing;
    bool converted = false;
    if (draft.id) {
        existing = item(*draft.id);
        if (!existing)
            return ErrorCode::SaveFailed;
        const bool renamed = existing->base().name.compare(units.first().name, Qt::CaseInsensitive) != 0;
        converted = existing->kind != draft.kind || (draft.kind != SellKind::Count && renamed);
        if (existing->hasHistory && converted)
            return ErrorCode::KindLocked;
        units.first().id = existing->base().id;
    }
    if (!existing || !existing->archived) {
        if (const auto unique = checkUnique(draft.id.value_or(0), name, units); !unique.ok())
            return unique.error();
    }

    Transaction transaction(m_db);
    qint64 id = draft.id.value_or(0);
    const Query saved = existing
        ? Query(m_db, u"UPDATE items SET name = ?, name_key = ?, category_id = ?, kind = ?, low_qty = ? WHERE id = ?"_s,
                {name, nameKey(name), draft.categoryId, int(draft.kind), draft.lowQty, id})
        : Query(m_db, u"INSERT INTO items(name, name_key, category_id, kind, low_qty, created_at) VALUES (?, ?, ?, ?, ?, ?)"_s,
                {name, nameKey(name), draft.categoryId, int(draft.kind), draft.lowQty, toStored(m_clock.now())});
    if (!saved.ok())
        return {ErrorCode::SaveFailed, {}, saved.error()};
    if (!existing)
        id = saved.lastId();

    // modal per kg tidak berlaku untuk gram
    if (converted && !Query(m_db, u"UPDATE items SET last_unit_cost = 0, has_cost = 0 WHERE id = ?"_s, {id}).ok())
        return ErrorCode::SaveFailed;

    if (existing) {
        for (const auto &old : existing->units) {
            const bool kept = std::any_of(units.begin(), units.end(), [&](const ItemUnit &u) { return u.id == old.id; });
            if (!kept && !Query(m_db, u"UPDATE item_units SET active = 0 WHERE id = ?"_s, {old.id}).ok())
                return ErrorCode::SaveFailed;
        }
    }
    for (const auto &unit : units) {
        const QVariant barcode = unit.barcode.isEmpty() ? QVariant(QMetaType(QMetaType::QString)) : QVariant(unit.barcode);
        const ItemUnit *old = existing ? existing->unit(unit.id) : nullptr;
        const Query q = old
            ? Query(m_db, u"UPDATE item_units SET name = ?, factor = ?, price = ?, barcode = ? WHERE id = ?"_s,
                    {unit.name, unit.factor, unit.price, barcode, unit.id})
            : Query(m_db, u"INSERT INTO item_units(item_id, name, factor, is_base, price, barcode) VALUES (?, ?, ?, ?, ?, ?)"_s,
                    {id, unit.name, unit.factor, unit.isBase, unit.price, barcode});
        if (!q.ok())
            return {ErrorCode::SaveFailed, {}, q.error()};
        if (old && old->price != unit.price
            && !audit(m_db, m_clock, actor, u"price"_s,
                      {{u"item"_s, name}, {u"unit"_s, unit.name}, {u"old"_s, old->price}, {u"new"_s, unit.price}}))
            return ErrorCode::SaveFailed;
    }
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return id;
}

Result<void> CatalogService::setArchived(qint64 id, bool archived, const Actor &actor)
{
    if (!m_auth.allowed(actor))
        return ErrorCode::NeedsOwner;
    const auto existing = item(id);
    if (!existing)
        return ErrorCode::SaveFailed;
    if (existing->archived == archived)
        return {};
    if (!archived) {
        if (auto unique = checkUnique(id, existing->name, existing->units); !unique.ok())
            return unique;
    }
    Transaction transaction(m_db);
    const Query q(m_db, u"UPDATE items SET archived = ? WHERE id = ?"_s, {archived, id});
    if (!q.ok() || !audit(m_db, m_clock, actor, archived ? u"archive"_s : u"unarchive"_s, {{u"item"_s, existing->name}})
        || !transaction.commit())
        return {ErrorCode::SaveFailed, {}, q.error()};
    return {};
}

} // namespace ks
