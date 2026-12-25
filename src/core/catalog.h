#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"
#include "core/quantity.h"

namespace ks {

class AuthService;

QString nameKey(const QString &name);
QString barcodeKey(const QString &code); // UPC dan EAN yang sama jadi satu

constexpr Rupiah kMaxPrice = 999'999'999;

struct Category
{
    qint64 id = 0;
    QString name;
    int color = 0;
    int sort = 0;
};

// satuan dasar 1000, dus isi 40 = 40000
struct ItemUnit
{
    qint64 id = 0;
    QString name;
    Milli factor = 1000;
    bool isBase = false;
    Rupiah price = 0;
    QString barcode;
};

struct Item
{
    qint64 id = 0;
    QString name;
    qint64 categoryId = 0;
    SellKind kind = SellKind::Count;
    Milli stockQty = 0;
    Rupiah averageCost = 0;
    bool hasCost = false;
    Milli lowQty = 0;
    bool archived = false;
    bool hasHistory = false;
    QList<ItemUnit> units;

    const ItemUnit &base() const { return units.first(); }
    const ItemUnit *unit(qint64 unitId) const;
    bool isLow() const { return lowQty > 0 && stockQty <= lowQty; }
};

struct ItemDraft
{
    std::optional<qint64> id;
    QString name;
    qint64 categoryId = 0;
    SellKind kind = SellKind::Count;
    Milli lowQty = 0;
    QList<ItemUnit> units;
};

struct BarcodeHit
{
    qint64 itemId;
    qint64 unitId;
    bool archived;
};

enum class ItemFilter { All, Low, Out, Archived };

class CatalogService
{
public:
    CatalogService(Database &db, const Clock &clock, const AuthService &auth) : m_db(db), m_clock(clock), m_auth(auth) {}

    void seedCategories(const QStringList &names);
    QList<Category> categories() const;
    Result<qint64> saveCategory(const Category &category, const Actor &actor);
    Result<void> removeCategory(qint64 id, const Actor &actor);

    Result<qint64> saveItem(const ItemDraft &draft, const Actor &actor);
    Result<void> setArchived(qint64 id, bool archived, const Actor &actor);

    std::optional<Item> item(qint64 id) const;
    std::optional<BarcodeHit> findBarcode(const QString &code) const;
    QList<Item> search(const QString &text, std::optional<qint64> categoryId, int limit = 200) const;
    // dari 30 hari terakhir
    QList<Item> frequent(int limit = 16) const;
    QList<Item> list(ItemFilter filter, const QString &text) const;
    int lowCount() const;

private:
    QList<Item> select(ItemFilter filter, std::optional<qint64> categoryId, const QString &text, int limit) const;
    Item read(const class Query &q) const;
    Result<void> checkUnique(qint64 itemId, const QString &name, const QList<ItemUnit> &units) const;

    Database &m_db;
    const Clock &m_clock;
    const AuthService &m_auth;
};

} // namespace ks
