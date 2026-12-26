#pragma once

#include "core/catalog.h"
#include "core/importfile.h"

namespace ks {

enum class RowProblem {
    NameMissing,
    NameTooLong,
    NameTwice,
    PriceMissing,
    PriceNotWhole,
    PriceTooHigh,
    CostMissing,
    QtyWrong,
    KindUnknown,
    UnitUnknown,
    PackIncomplete,
    PackSizeWrong,
    PackTwice,
    BarcodeDamaged,
    BarcodeTwice,
    BarcodeTaken,
    UnitDiffers,
    PackDiffers,
    PackUnknown,
    FormulaFailed,
    DateInstead,
    PriceTooLow,
    BarcodeOfPack,
    ItemTwice,
    TwoBarcodes,
    ValueDiffers,
    PricesApart,
    StockOnce,
    CostOnce
};

QString rowProblemText(RowProblem problem, const QStringList &args);

struct PriceChange
{
    ItemUnit unit; // dengan harganya sekarang
    Rupiah price = 0;
};

struct ImportRow
{
    enum class Status { New, Existing, Problem };

    Status status = Status::New;
    int line = 0;
    ItemDraft draft;
    QString category;
    Milli stock = 0;
    Rupiah unitCost = 0;
    std::optional<qint64> existingId;
    QList<ItemUnit> current; // satuan dan harganya sekarang di aplikasi
    Rupiah currentCost = 0;
    std::optional<RowProblem> problem;
    QStringList args;

    QList<PriceChange> changes() const;
};

struct ImportPlan
{
    QList<ImportRow> rows;
    QStringList unused; // judul kolom yang tidak dikenal
    bool shrunk = false; // kebanyakan harganya kehilangan ribuan
    int count(ImportRow::Status status) const;
};

enum class ExistingItems { Skip, UpdatePrice };

struct ImportResult
{
    int added = 0;
    int updated = 0;
};

class ImportService
{
public:
    ImportService(Database &db, const Clock &clock, CatalogService &catalog, const AuthService &auth)
        : m_db(db), m_clock(clock), m_catalog(catalog), m_auth(auth)
    {
    }

    Result<ImportPlan> plan(const QList<SheetRow> &rows) const;
    // semua atau tidak sama sekali
    Result<ImportResult> save(const ImportPlan &plan, ExistingItems existing, const Actor &actor);

private:
    Database &m_db;
    const Clock &m_clock;
    CatalogService &m_catalog;
    const AuthService &m_auth;
};

} // namespace ks
