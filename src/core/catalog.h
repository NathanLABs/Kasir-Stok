#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"
#include "core/quantity.h"

namespace ks {

class AuthService;

// Nama untuk dicari dan dibandingkan: huruf kecil, tanpa spasi berlebih.
QString nameKey(const QString &name);

constexpr Rupiah kMaxPrice = 999'999'999;

struct Category
{
    qint64 id = 0;
    QString name;
    int color = 0; // 0 sampai 7, warnanya ditentukan tampilan
    int sort = 0;
};

// Satuan jual. Satuan dasar berisi 1000; dus isi 40 pcs berisi 40000.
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
    Rupiah averageCost = 0; // per satuan dasar
    bool hasCost = false;
    Milli lowQty = 0; // 0: tanpa pengingat
    bool archived = false;
    bool hasHistory = false;
    QList<ItemUnit> units; // satuan dasar selalu pertama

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

// Barang, satuan, barcode, dan kategori.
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
    // Semua kata harus ada di nama atau barcode. Barang yang diarsipkan tidak ikut.
    QList<Item> search(const QString &text, std::optional<qint64> categoryId, int limit = 200) const;
    // Paling sering muncul di transaksi 30 hari terakhir. Toko baru: barang tanpa barcode dulu, lalu urut nama.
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
