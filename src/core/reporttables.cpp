#include "core/reporttables.h"

#include "core/sales.h"

#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

struct TableText
{
    Q_DECLARE_TR_FUNCTIONS(ReportTable)
};

QString ledgerKind(LedgerRow::Kind kind)
{
    switch (kind) {
    case LedgerRow::Kind::Sale: return TableText::tr("Penjualan");
    case LedgerRow::Kind::Void: return TableText::tr("Batal", "transaksi");
    case LedgerRow::Kind::Return: return TableText::tr("Retur");
    }
    return {};
}

QString sellKind(SellKind kind)
{
    switch (kind) {
    case SellKind::Count: return TableText::tr("Hitungan");
    case SellKind::Weight: return TableText::tr("Timbangan");
    case SellKind::Volume: return TableText::tr("Takaran");
    }
    return {};
}

} // namespace

QList<SheetTable> reportTables(const ReportService &reports, const DateRange &range, const ShopInfo &shop)
{
    const auto summary = reports.summary(range);
    SheetTable overview{TableText::tr("Ringkasan"), {TableText::tr("Keterangan"), TableText::tr("Nilai")}, {}};
    const auto add = [&overview](const QString &name, const Cell &value) { overview.rows << QList<Cell>{Cell::of(name), value}; };
    add(TableText::tr("Toko"), Cell::of(shop.name));
    add(TableText::tr("Dari"), Cell::day(range.from));
    add(TableText::tr("Sampai"), Cell::day(range.to));
    add(TableText::tr("Omzet"), Cell::money(summary.revenue));
    add(TableText::tr("Laba kotor"), Cell::money(summary.profit));
    add(TableText::tr("Uang retur"), Cell::money(summary.returned));
    add(TableText::tr("Transaksi"), Cell::count(summary.sales));
    add(TableText::tr("Transaksi batal"), Cell::count(summary.voided));
    add(TableText::tr("Rata-rata belanja"), Cell::money(summary.average()));

    const bool monthly = range.monthly();
    SheetTable days{monthly ? TableText::tr("Omzet per bulan") : TableText::tr("Omzet per hari"),
                    {monthly ? TableText::tr("Bulan") : TableText::tr("Tanggal"), TableText::tr("Transaksi"), TableText::tr("Omzet"), TableText::tr("Laba kotor")},
                    {}};
    for (const auto &point : reports.points(range))
        days.rows << QList<Cell>{monthly ? Cell::of(point.start.toString(u"yyyy-MM"_s)) : Cell::day(point.start), Cell::count(point.sales), Cell::money(point.revenue),
                                 Cell::money(point.profit)};

    SheetTable methods{TableText::tr("Cara bayar"), {TableText::tr("Cara bayar"), TableText::tr("Jumlah")}, {}};
    const auto amounts = reports.methods(range);
    for (size_t i = 0; i < amounts.size(); ++i)
        methods.rows << QList<Cell>{Cell::of(payMethodText(PayMethod(i))), Cell::money(amounts[i])};

    SheetTable sold{TableText::tr("Barang terjual"),
                    {TableText::tr("Barang"), TableText::tr("Banyaknya"), TableText::tr("Satuan"), TableText::tr("Omzet"), TableText::tr("Laba kotor")},
                    {}};
    for (const auto &item : reports.items(range))
        sold.rows << QList<Cell>{Cell::of(item.name), Cell::quantity(item.qty), Cell::of(item.unit), Cell::money(item.revenue), Cell::money(item.profit)};

    SheetTable ledger{TableText::tr("Daftar transaksi"),
                      {TableText::tr("Tanggal"), TableText::tr("Jam"), TableText::tr("Nomor"), TableText::tr("Jenis"), TableText::tr("Barang"), TableText::tr("Cara bayar"),
                       TableText::tr("Pelanggan"), TableText::tr("Kasir"), TableText::tr("Total"), TableText::tr("Omzet"), TableText::tr("Masuk kasbon")},
                      {}};
    for (const auto &row : reports.ledger(range))
        ledger.rows << QList<Cell>{Cell::day(row.at.date()), Cell::time(row.at.time()), Cell::of(receiptNumber(row.number, row.saleDay, row.at.date())), Cell::of(ledgerKind(row.kind)), Cell::of(row.items),
                                   Cell::of(payMethodText(row.method)), row.customer.isEmpty() ? Cell() : Cell::of(row.customer), Cell::of(row.cashier), Cell::money(row.total),
                                   Cell::money(row.revenue), row.debt ? Cell::money(row.debt) : Cell()};
    return {overview, days, methods, sold, ledger};
}

QStringList itemHeaders()
{
    return {TableText::tr("Nama"),          TableText::tr("Kategori"),     TableText::tr("Cara jual"),     TableText::tr("Satuan"),  TableText::tr("Harga modal"),
            TableText::tr("Harga jual"),    TableText::tr("Stok awal"),    TableText::tr("Barcode"),       TableText::tr("Ingatkan sisa"), TableText::tr("Kemasan"),
            TableText::tr("Isi kemasan"),   TableText::tr("Harga kemasan"), TableText::tr("Barcode kemasan")};
}

SheetTable itemTable(const CatalogService &catalog)
{
    QHash<qint64, QString> categories;
    for (const auto &category : catalog.categories())
        categories.insert(category.id, category.name);
    SheetTable table{TableText::tr("Daftar barang"), itemHeaders(), {}};
    const auto code = [](const QString &barcode) { return barcode.isEmpty() ? Cell() : Cell::of(barcode); };
    for (const auto &item : catalog.list(ItemFilter::All, {})) {
        const auto &base = item.base();
        for (qsizetype i = 0; i < qMax<qsizetype>(1, item.units.size() - 1); ++i) {
            QList<Cell> row{Cell::of(item.name), Cell::of(categories.value(item.categoryId)), Cell::of(sellKind(item.kind)), Cell::of(base.name),
                            item.hasCost ? Cell::money(item.averageCost) : Cell(), Cell::money(base.price), Cell::quantity(item.stockQty), code(base.barcode),
                            item.lowQty > 0 ? Cell::quantity(item.lowQty) : Cell()};
            if (i + 1 < item.units.size()) {
                const auto &pack = item.units[i + 1];
                row << Cell::of(pack.name) << Cell::quantity(pack.factor) << Cell::money(pack.price) << code(pack.barcode);
            }
            table.rows << row;
        }
    }
    return table;
}

} // namespace ks
