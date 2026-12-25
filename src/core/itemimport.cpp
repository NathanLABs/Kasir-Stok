#include "core/itemimport.h"

#include "core/audit.h"
#include "core/auth.h"
#include "core/numbertext.h"
#include "core/settings.h"
#include "core/stock.h"

#include <QCoreApplication>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

struct ImportText
{
    Q_DECLARE_TR_FUNCTIONS(ItemImport)
};

enum Column { Name, CategoryName, Kind, Unit, Cost, Price, Stock, Barcode, Low, Pack, PackSize, PackPrice, PackBarcode, ColumnCount };

// dua bahasa sekaligus, gak ikut bahasa aplikasi
const QStringList kHeaders[ColumnCount] = {{u"nama"_s, u"nama barang"_s, u"name"_s, u"item"_s, u"item name"_s},
                                           {u"kategori"_s, u"category"_s},
                                           {u"cara jual"_s, u"sold by"_s},
                                           {u"satuan"_s, u"unit"_s},
                                           {u"harga modal"_s, u"modal"_s, u"cost"_s},
                                           {u"harga jual"_s, u"harga"_s, u"price"_s},
                                           {u"stok awal"_s, u"stok"_s, u"opening stock"_s, u"stock"_s},
                                           {u"barcode"_s},
                                           {u"ingatkan sisa"_s, u"remind at"_s},
                                           {u"kemasan"_s, u"pack"_s},
                                           {u"isi kemasan"_s, u"pack size"_s},
                                           {u"harga kemasan"_s, u"pack price"_s},
                                           {u"barcode kemasan"_s, u"pack barcode"_s}};

const QStringList kKinds[] = {{u"hitungan"_s, u"by count"_s, u"count"_s}, {u"timbangan"_s, u"by weight"_s, u"weight"_s}, {u"takaran"_s, u"by volume"_s, u"volume"_s}};

QString columnTitle(Column column)
{
    switch (column) {
    case Name: return ImportText::tr("Nama");
    case CategoryName: return ImportText::tr("Kategori");
    case Kind: return ImportText::tr("Cara jual");
    case Unit: return ImportText::tr("Satuan");
    case Cost: return ImportText::tr("Harga modal");
    case Price: return ImportText::tr("Harga jual");
    case Stock: return ImportText::tr("Stok awal");
    case Barcode: return ImportText::tr("Barcode");
    case Low: return ImportText::tr("Ingatkan sisa");
    case Pack: return ImportText::tr("Kemasan");
    case PackSize: return ImportText::tr("Isi kemasan");
    case PackPrice: return ImportText::tr("Harga kemasan");
    case PackBarcode: return ImportText::tr("Barcode kemasan");
    case ColumnCount: break;
    }
    return {};
}

QString unitFor(SellKind kind, const QString &written)
{
    const auto key = nameKey(written);
    if (kind == SellKind::Count)
        return key.isEmpty() ? u"pcs"_s : written.simplified();
    static const QHash<QString, QString> weights{{QString(), u"kg"_s}, {u"kg"_s, u"kg"_s}, {u"kilo"_s, u"kg"_s}, {u"kilogram"_s, u"kg"_s}, {u"ons"_s, u"ons"_s},
                                                 {u"gram"_s, u"gram"_s}, {u"gr"_s, u"gram"_s}, {u"g"_s, u"gram"_s}};
    static const QHash<QString, QString> volumes{{QString(), u"liter"_s}, {u"liter"_s, u"liter"_s}, {u"litre"_s, u"liter"_s}, {u"ltr"_s, u"liter"_s},
                                                 {u"l"_s, u"liter"_s}, {u"ml"_s, u"ml"_s}, {u"mililiter"_s, u"ml"_s}};
    return (kind == SellKind::Weight ? weights : volumes).value(key);
}

bool checkDigitOk(const QString &code)
{
    int sum = 0;
    for (qsizetype i = 0; i < code.size(); ++i)
        sum += (code[code.size() - 1 - i].unicode() - u'0') * (i % 2 ? 3 : 1);
    return sum % 10 == 0;
}

// #N/A, #REF!, #DIV/0! dan teman-temannya
bool isFormulaError(const QString &text)
{
    static const QRegularExpression rx(u"^#(N/A|REF!|VALUE!|DIV/0!|NAME\\?|NUM!|NULL!|SPILL!|CALC!)$"_s);
    return rx.match(text.trimmed()).hasMatch();
}

// kosong = rusak
std::optional<QString> barcodeOf(const SheetText &cell)
{
    static const QRegularExpression spoiled(u"^\\d+[.,]\\d+E[+]?\\d+$"_s, QRegularExpression::CaseInsensitiveOption);
    auto code = cell.text;
    code.removeIf([](QChar c) { return c.isSpace(); });
    if (cell.number) {
        const auto number = wholeFromNumber(code);
        if (!number || *number < 0)
            return {};
        code = QString::number(*number);
        if (code.size() > 15) // Excel cuma ingat 15 angka
            return {};
        // nol di depannya hilang waktu dibaca sebagai angka
        if (code.size() == 11 && checkDigitOk(code))
            code.prepend(u'0');
        return code;
    }
    if (spoiled.match(code).hasMatch() || code.size() > longest::kBarcode)
        return {};
    return code;
}

} // namespace

QString rowProblemText(RowProblem problem, const QStringList &args)
{
    const auto first = args.value(0), second = args.value(1);
    switch (problem) {
    case RowProblem::NameMissing: return ImportText::tr("Namanya belum diisi.");
    case RowProblem::NameTooLong: return ImportText::tr("Namanya terlalu panjang, paling banyak %1 huruf.").arg(longest::kItemName);
    case RowProblem::NameTwice: return ImportText::tr("Nama ini sudah ada di baris %1.").arg(first);
    case RowProblem::PriceMissing: return ImportText::tr("Harga jualnya belum diisi.");
    case RowProblem::PriceNotWhole: return ImportText::tr("%1 tidak terbaca: %2. Contoh yang benar: 3500.").arg(first, second);
    case RowProblem::PriceTooHigh: return ImportText::tr("%1 paling besar 999.999.999.").arg(first);
    case RowProblem::CostMissing: return ImportText::tr("Harga modalnya belum diisi, padahal ada stok awalnya.");
    case RowProblem::QtyWrong: return ImportText::tr("%1 belum benar: %2.").arg(first, second);
    case RowProblem::KindUnknown: return ImportText::tr("Cara jual %1 tidak ada. Pakai Hitungan, Timbangan, atau Takaran.").arg(first);
    case RowProblem::UnitUnknown: return ImportText::tr("Satuan %1 tidak cocok. Pakai kg, ons, gram, liter, atau ml.").arg(first);
    case RowProblem::PackIncomplete: return ImportText::tr("Kemasan perlu nama, isi, dan harganya.");
    case RowProblem::PackSizeWrong: return ImportText::tr("Isi kemasan %1 belum benar.").arg(first);
    case RowProblem::PackTwice: return ImportText::tr("Kemasan %1 tertulis dua kali.").arg(first);
    case RowProblem::BarcodeDamaged: return ImportText::tr("Barcode %1 rusak di Excel. Ketik ulang sebagai Teks.").arg(first);
    case RowProblem::BarcodeTwice: return ImportText::tr("Barcode %1 sudah dipakai di baris %2.").arg(first, second);
    case RowProblem::BarcodeTaken: return ImportText::tr("Barcodenya sudah dipakai %1.").arg(first);
    case RowProblem::UnitDiffers: return ImportText::tr("Satuannya di aplikasi %1. Samakan dulu supaya harganya benar.").arg(first);
    case RowProblem::PackDiffers: return ImportText::tr("Isi %1 di aplikasi %2. Samakan dulu supaya harganya benar.").arg(first, second);
    case RowProblem::PackUnknown: return ImportText::tr("Kemasan %1 belum ada di aplikasi. Tambah dulu di barangnya.").arg(first);
    case RowProblem::FormulaFailed: return ImportText::tr("%1 berisi %2. Betulkan rumusnya di Excel.").arg(first, second);
    }
    return {};
}

int ImportPlan::count(ImportRow::Status status) const
{
    return int(std::count_if(rows.begin(), rows.end(), [status](const ImportRow &row) { return row.status == status; }));
}

Result<ImportPlan> ImportService::plan(const QList<SheetRow> &rows) const
{
    if (rows.isEmpty())
        return ErrorCode::ImportEmpty;
    int place[ColumnCount];
    std::fill(std::begin(place), std::end(place), -1);
    for (qsizetype i = 0; i < rows[0].cells.size(); ++i) {
        const auto key = nameKey(rows[0].cells[i].text);
        for (int column = 0; column < ColumnCount; ++column) {
            if (place[column] < 0 && kHeaders[column].contains(key))
                place[column] = int(i);
        }
    }
    QStringList missing;
    for (const auto column : {Name, Price}) {
        if (place[column] < 0)
            missing << columnTitle(column);
    }
    if (!missing.isEmpty())
        return {ErrorCode::ImportColumns, {missing.join(u", "_s)}};
    if (rows.size() == 1)
        return ErrorCode::ImportEmpty;

    QHash<QString, Item> byName;
    QHash<QString, qint64> byBarcode;
    QHash<qint64, QString> names;
    for (const auto &item : m_catalog.list(ItemFilter::All, {})) {
        byName.insert(nameKey(item.name), item);
        names.insert(item.id, item.name);
        for (const auto &unit : item.units) {
            if (!unit.barcode.isEmpty())
                byBarcode.insert(barcodeKey(unit.barcode), item.id);
        }
    }

    ImportPlan plan;
    QList<ImportRow> newOnly; // masalah yang cuma penting buat barang baru
    QList<bool> unitWritten;
    QHash<QString, qsizetype> seenNames;
    QHash<QString, int> seenBarcodes;
    for (qsizetype r = 1; r < rows.size(); ++r) {
        const auto &source = rows[r];
        const auto cell = [&](Column column) { return place[column] < 0 ? SheetText() : source.cells.value(place[column]); };
        const auto filled = [&](Column column) { return !cell(column).text.trimmed().isEmpty(); };
        ImportRow row;
        row.line = source.line;
        const auto fail = [&source](ImportRow &target, RowProblem problem, const QStringList &args = {}) {
            if (target.problem)
                return;
            target.status = ImportRow::Status::Problem;
            target.problem = problem;
            target.args = args;
            target.line = source.line;
        };
        ImportRow stockPart;
        for (int i = 0; i < ColumnCount; ++i) {
            const auto column = Column(i);
            if (isFormulaError(cell(column).text))
                fail(column == Stock || column == Cost || column == Low ? stockPart : row, RowProblem::FormulaFailed, {columnTitle(column), cell(column).text.trimmed()});
        }
        const auto money = [&](Column column, ImportRow &target) -> Rupiah {
            const auto written = cell(column);
            const auto amount = written.number ? wholeFromNumber(written.text) : parseRupiah(written.text);
            if (!amount || *amount < 0) {
                fail(target, RowProblem::PriceNotWhole, {columnTitle(column), written.text.trimmed()});
                return 0;
            }
            if (*amount > kMaxPrice)
                fail(target, RowProblem::PriceTooHigh, {columnTitle(column)});
            return *amount;
        };
        const auto quantity = [&](Column column) -> Milli {
            const auto written = cell(column);
            const auto qty = written.number ? milliFromNumber(written.text) : parseQty(written.text, row.draft.kind, true);
            if (!qty || *qty < 0 || *qty > kMaxQty || (row.draft.kind == SellKind::Count && *qty % 1000 != 0)) {
                fail(stockPart, RowProblem::QtyWrong, {columnTitle(column), written.text.trimmed()});
                return 0;
            }
            return *qty;
        };
        const auto barcode = [&](Column column) -> QString {
            const auto code = barcodeOf(cell(column));
            if (!code)
                fail(row, RowProblem::BarcodeDamaged, {cell(column).text.trimmed()});
            return code.value_or(QString());
        };

        row.draft.name = cell(Name).text.simplified();
        const auto key = nameKey(row.draft.name);
        const auto earlier = seenNames.constFind(key);
        const bool again = !key.isEmpty() && earlier != seenNames.constEnd();
        const bool pack = filled(Pack) || filled(PackSize) || filled(PackPrice) || filled(PackBarcode);
        if (again)
            row.draft.kind = plan.rows[*earlier].draft.kind;

        if (key.isEmpty())
            fail(row, RowProblem::NameMissing);
        else if (row.draft.name.size() > longest::kItemName)
            fail(row, RowProblem::NameTooLong);
        row.category = cell(CategoryName).text.simplified().left(longest::kCategory);
        if (row.category.isEmpty())
            row.category = ImportText::tr("Lainnya", "kategori");
        if (filled(Kind)) {
            const auto written = nameKey(cell(Kind).text);
            const auto known = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const QStringList &words) { return words.contains(written); });
            if (known == std::end(kKinds))
                fail(row, RowProblem::KindUnknown, {cell(Kind).text.simplified()});
            else
                row.draft.kind = SellKind(known - std::begin(kKinds));
        }
        ItemUnit base{0, unitFor(row.draft.kind, cell(Unit).text).left(longest::kUnitName), 1000, true, 0, {}};
        if (base.name.isEmpty())
            fail(row, RowProblem::UnitUnknown, {cell(Unit).text.simplified()});
        if (filled(Price))
            base.price = money(Price, row);
        if (base.price == 0 && !again)
            fail(row, RowProblem::PriceMissing);
        if (filled(Cost))
            row.unitCost = money(Cost, stockPart);
        if (filled(Stock))
            row.stock = quantity(Stock);
        if (row.stock > 0 && !filled(Cost))
            fail(stockPart, RowProblem::CostMissing);
        if (filled(Low))
            row.draft.lowQty = quantity(Low);
        base.barcode = barcode(Barcode);
        row.draft.units << base;

        std::optional<ItemUnit> more;
        if (pack) {
            more = ItemUnit{0, cell(Pack).text.simplified().left(longest::kUnitName), 0, false, filled(PackPrice) ? money(PackPrice, row) : 0, barcode(PackBarcode)};
            const auto size = cell(PackSize);
            more->factor = (size.number ? milliFromNumber(size.text) : parseQty(size.text, row.draft.kind)).value_or(0);
            if (more->name.isEmpty() || !filled(PackSize) || more->price == 0)
                fail(row, RowProblem::PackIncomplete);
            else if (more->factor <= 0 || more->factor == 1000 || more->factor > kMaxQty || (row.draft.kind == SellKind::Count && more->factor % 1000 != 0))
                fail(row, RowProblem::PackSizeWrong, {size.text.trimmed()});
        }

        // nama yang sama di baris berikutnya = kemasan lain dari barang itu
        if (again) {
            auto &target = plan.rows[*earlier];
            const auto &first = target.draft.units.first();
            const bool sameItem = pack && (base.price == 0 || base.price == first.price) && (base.barcode.isEmpty() || base.barcode == first.barcode);
            if (!sameItem) {
                row.problem.reset();
                fail(row, RowProblem::NameTwice, {QString::number(target.line)});
                plan.rows << row;
                newOnly << ImportRow();
                unitWritten << false;
                continue;
            }
            if (row.problem)
                fail(target, *row.problem, row.args);
            if (stockPart.problem)
                fail(newOnly[*earlier], *stockPart.problem, stockPart.args);
            for (const auto &unit : target.draft.units) {
                if (unit.name.compare(more->name, Qt::CaseInsensitive) == 0)
                    fail(target, RowProblem::PackTwice, {more->name});
            }
            if (!more->barcode.isEmpty()) {
                if (const auto at = seenBarcodes.value(barcodeKey(more->barcode)))
                    fail(target, RowProblem::BarcodeTwice, {more->barcode, QString::number(at)});
                seenBarcodes.insert(barcodeKey(more->barcode), source.line);
            }
            target.draft.units << *more;
            continue;
        }
        if (more) {
            if (nameKey(more->name) == nameKey(base.name))
                fail(row, RowProblem::PackTwice, {more->name});
            row.draft.units << *more;
        }
        for (const auto &unit : row.draft.units) {
            if (unit.barcode.isEmpty())
                continue;
            const auto code = barcodeKey(unit.barcode);
            if (const auto at = seenBarcodes.value(code))
                fail(row, RowProblem::BarcodeTwice, {unit.barcode, QString::number(at)});
            else
                seenBarcodes.insert(code, source.line);
        }
        if (!key.isEmpty())
            seenNames.insert(key, plan.rows.size());
        plan.rows << row;
        newOnly << stockPart;
        unitWritten << filled(Unit);
    }

    for (qsizetype r = 0; r < plan.rows.size(); ++r) {
        auto &row = plan.rows[r];
        if (row.problem)
            continue;
        const auto refuse = [&row](RowProblem problem, const QStringList &args) {
            row.status = ImportRow::Status::Problem;
            row.problem = problem;
            row.args = args;
        };
        std::optional<Item> known;
        if (const auto it = byName.constFind(nameKey(row.draft.name)); it != byName.constEnd())
            known = *it;
        for (const auto &unit : row.draft.units) {
            const auto owner = unit.barcode.isEmpty() ? 0 : byBarcode.value(barcodeKey(unit.barcode));
            if (owner == 0)
                continue;
            if (!known)
                known = byName.value(nameKey(names.value(owner)));
            if (known->id != owner)
                refuse(RowProblem::BarcodeTaken, {names.value(owner)});
        }
        if (row.problem)
            continue;
        if (!known) {
            if (newOnly[r].problem) {
                row.line = newOnly[r].line;
                refuse(*newOnly[r].problem, newOnly[r].args);
            }
            continue;
        }
        row.existingId = known->id;
        row.status = ImportRow::Status::Existing;
        if (unitWritten[r] && nameKey(known->base().name) != nameKey(row.draft.units.first().name)) {
            refuse(RowProblem::UnitDiffers, {known->base().name});
            continue;
        }
        for (const auto &wanted : row.draft.units) {
            if (wanted.isBase || row.problem)
                continue;
            const auto same = std::find_if(known->units.begin(), known->units.end(), [&](const ItemUnit &unit) { return !unit.isBase && nameKey(unit.name) == nameKey(wanted.name); });
            if (same == known->units.end())
                refuse(RowProblem::PackUnknown, {wanted.name});
            else if (same->factor != wanted.factor)
                refuse(RowProblem::PackDiffers, {wanted.name, formatQty(same->factor) + u' ' + known->base().name});
        }
    }
    return plan;
}

Result<ImportResult> ImportService::save(const ImportPlan &plan, ExistingItems existing, const Actor &actor)
{
    if (!m_auth.allowed(actor))
        return ErrorCode::NeedsOwner;
    ImportResult result;
    Transaction transaction(m_db);
    QHash<QString, qint64> categories;
    int sort = 0;
    for (const auto &category : m_catalog.categories()) {
        categories.insert(nameKey(category.name), category.id);
        sort = qMax(sort, category.sort + 1);
    }
    for (const auto &row : plan.rows) {
        if (row.status == ImportRow::Status::Problem || (row.status == ImportRow::Status::Existing && existing == ExistingItems::Skip))
            continue;
        if (row.status == ImportRow::Status::Existing) {
            const auto item = m_catalog.item(*row.existingId);
            if (!item)
                return ErrorCode::SaveFailed;
            ItemDraft draft{item->id, item->name, item->categoryId, item->kind, item->lowQty, item->units};
            draft.units.first().price = row.draft.units.first().price;
            for (auto &unit : draft.units) {
                for (const auto &wanted : row.draft.units) {
                    if (!unit.isBase && !wanted.isBase && unit.factor == wanted.factor && nameKey(unit.name) == nameKey(wanted.name))
                        unit.price = wanted.price;
                }
            }
            if (const auto saved = m_catalog.saveItem(draft, actor); !saved.ok())
                return saved.error();
            ++result.updated;
            continue;
        }
        auto draft = row.draft;
        auto &category = categories[nameKey(row.category)];
        if (category == 0) {
            const auto made = m_catalog.saveCategory({0, row.category, sort % 8, sort}, actor);
            if (!made.ok())
                return made.error();
            category = made.value();
            ++sort;
        }
        draft.categoryId = category;
        const auto id = m_catalog.saveItem(draft, actor);
        if (!id.ok())
            return id.error();
        if (row.stock > 0) {
            const auto moved = applyMove(m_db, m_clock, {id.value(), MoveKind::In, row.stock, mulDivRound(row.unitCost, row.stock, 1000), {}, {}, ImportText::tr("Impor")}, actor);
            if (!moved.ok())
                return moved.error();
        } else if (row.unitCost > 0) {
            if (const auto kept = rememberCost(m_db, id.value(), row.unitCost); !kept.ok())
                return kept.error();
        }
        ++result.added;
    }
    if (!audit(m_db, m_clock, actor, u"import"_s, {{u"added"_s, result.added}, {u"updated"_s, result.updated}}) || !transaction.commit())
        return ErrorCode::SaveFailed;
    return result;
}

} // namespace ks
