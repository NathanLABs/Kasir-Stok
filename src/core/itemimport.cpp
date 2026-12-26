#include "core/itemimport.h"

#include "core/audit.h"
#include "core/auth.h"
#include "core/numbertext.h"
#include "core/settings.h"
#include "core/stock.h"

#include <QCoreApplication>
#include <QRegularExpression>
#include <QSet>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

struct ImportText
{
    Q_DECLARE_TR_FUNCTIONS(ItemImport)
};

enum Column { Name, CategoryName, Kind, Unit, Cost, Price, Stock, Barcode, Low, Pack, PackSize, PackPrice, PackBarcode, ColumnCount };

struct Titles
{
    QStringList exact, similar;
};

// dua bahasa sekaligus, tidak ikut bahasa aplikasi
const Titles kTitles[ColumnCount] = {{{u"nama"_s, u"name"_s}, {u"nama barang"_s, u"nama produk"_s, u"produk"_s, u"barang"_s, u"item"_s, u"item name"_s}},
                                     {{u"kategori"_s, u"category"_s}, {}},
                                     {{u"cara jual"_s, u"sold by"_s}, {}},
                                     {{u"satuan"_s, u"unit"_s}, {}},
                                     {{u"harga modal"_s, u"cost"_s}, {u"modal"_s, u"harga beli"_s, u"harga pokok"_s, u"hpp"_s}},
                                     {{u"harga jual"_s, u"price"_s}, {u"harga"_s, u"selling price"_s}},
                                     {{u"stok awal"_s, u"opening stock"_s}, {u"stok"_s, u"stock"_s, u"jumlah stok"_s, u"sisa stok"_s}},
                                     {{u"barcode"_s}, {u"kode barcode"_s, u"nomor barcode"_s, u"no barcode"_s}},
                                     {{u"ingatkan sisa"_s, u"remind at"_s}, {u"stok minimum"_s, u"stok minimal"_s}},
                                     {{u"kemasan"_s, u"pack"_s}, {}},
                                     {{u"isi kemasan"_s, u"pack size"_s}, {}},
                                     {{u"harga kemasan"_s, u"pack price"_s}, {}},
                                     {{u"barcode kemasan"_s, u"pack barcode"_s}, {}}};

// "Harga Jual (Rp) *" sama dengan "harga jual", tapi "Harga (Beli)" jangan jadi "harga"
QString titleKey(QString title)
{
    static const QRegularExpression harmless(u"\\(\\s*(rp\\.?|idr|rupiah|wajib|wajib diisi|opsional|boleh kosong|required|optional|(per )?pcs)\\s*\\)"_s, QRegularExpression::CaseInsensitiveOption),
        marks(u"[*:.()]"_s);
    return nameKey(title.replace(harmless, u" "_s).replace(marks, u" "_s));
}

bool isAboutPrice(const QString &title)
{
    const auto words = title.split(u' ');
    return words.contains(u"harga"_s) || words.contains(u"jual"_s) || words.contains(u"price"_s);
}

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

const QHash<QString, QString> kWeights{{u"kg"_s, u"kg"_s}, {u"kgs"_s, u"kg"_s}, {u"kilo"_s, u"kg"_s}, {u"kilogram"_s, u"kg"_s}, {u"ons"_s, u"ons"_s},
                                        {u"gram"_s, u"gram"_s}, {u"gr"_s, u"gram"_s}, {u"grm"_s, u"gram"_s}, {u"g"_s, u"gram"_s}};
const QHash<QString, QString> kVolumes{{u"liter"_s, u"liter"_s}, {u"litre"_s, u"liter"_s}, {u"ltr"_s, u"liter"_s}, {u"lt"_s, u"liter"_s}, {u"l"_s, u"liter"_s},
                                        {u"ml"_s, u"ml"_s}, {u"mililiter"_s, u"ml"_s}};

// "Kg.", "/kg", dan "per kg" sama saja
QString plainUnit(const QString &written)
{
    static const QRegularExpression extra(u"^(/|per )\\s*|\\.+$"_s, QRegularExpression::CaseInsensitiveOption);
    return written.simplified().remove(extra).trimmed();
}

QString unitFor(SellKind kind, const QString &written)
{
    const auto key = nameKey(plainUnit(written));
    if (kind == SellKind::Count)
        return key.isEmpty() ? u"pcs"_s : plainUnit(written);
    if (key.isEmpty())
        return kind == SellKind::Weight ? u"kg"_s : u"liter"_s;
    return (kind == SellKind::Weight ? kWeights : kVolumes).value(key);
}

SellKind kindOf(const QString &unit)
{
    const auto key = nameKey(plainUnit(unit));
    return kWeights.contains(key) ? SellKind::Weight : kVolumes.contains(key) ? SellKind::Volume : SellKind::Count;
}

// 15.000 yang diketik di Excel berbahasa Inggris jadi 15, 3.500 jadi 3.5
bool lostThousands(const SheetText &cell)
{
    static const QRegularExpression short_(u"^\\d{1,3}[.,]\\d{1,2}$"_s);
    if (cell.number) {
        const auto amount = milliFromNumber(cell.text);
        return amount && *amount > 0 && *amount < 1'000'000 && (*amount % 1000 != 0 || *amount < 100'000);
    }
    const auto amount = parseRupiah(cell.text);
    return amount ? *amount > 0 && *amount < 100 : short_.match(cell.text.trimmed()).hasMatch();
}

// jauh di bawah pasangannya, misalnya modal 13 untuk harga 15.000
bool tooFar(Rupiah small, Rupiah big)
{
    return small > 0 && small <= big / 50;
}

bool checkDigitOk(const QString &code)
{
    int sum = 0;
    for (qsizetype i = 0; i < code.size(); ++i)
        sum += (code[code.size() - 1 - i].unicode() - u'0') * (i % 2 ? 3 : 1);
    return sum % 10 == 0;
}

// #N/A, #REF!, #DIV/0! dan sejenisnya
bool isFormulaError(const QString &text)
{
    static const QRegularExpression rx(u"^#(N/A|REF!|VALUE!|DIV/0!|NAME\\?|NUM!|NULL!|SPILL!|CALC!|ERROR!)$"_s);
    return rx.match(text.trimmed()).hasMatch();
}

bool hasTwoBarcodes(const QString &text)
{
    static const QRegularExpression two(u"\\d{8,}\\D+\\d{8,}"_s);
    return two.match(text).hasMatch();
}

// kosong = rusak
std::optional<QString> barcodeOf(const SheetText &cell)
{
    static const QRegularExpression spoiled(u"^\\d+([.,]\\d+)?E[+]?\\d+$"_s, QRegularExpression::CaseInsensitiveOption), wrapped(u"^(=\"(.*)\"|'(.*))$"_s),
        thousands(u"^\\d{1,3}([.,]\\d{3}){3,}$"_s), decimals(u"^(\\d{8,})[.,](\\d+)$"_s), nothing(u"^[\\W0]*$"_s);
    auto code = cell.text;
    code.removeIf([](QChar c) { return c.isSpace() || c.category() == QChar::Other_Format; });
    if (const auto m = wrapped.match(code); m.hasMatch())
        code = m.captured(2) + m.captured(3);
    if (nothing.match(code).hasMatch())
        return QString();
    if (cell.number) {
        const auto number = wholeFromNumber(code);
        if (!number || *number < 0)
            return {};
        code = QString::number(*number);
        if (code.size() > 15) // Excel hanya menyimpan 15 angka
            return {};
        // nol di depannya hilang waktu dibaca sebagai angka
        if (code.size() == 11 && checkDigitOk(code))
            code.prepend(u'0');
        return code;
    }
    if (thousands.match(code).hasMatch())
        code.remove(QRegularExpression(u"[.,]"_s));
    if (const auto m = decimals.match(code); m.hasMatch()) {
        if (m.capturedView(2).count(u'0') != m.capturedLength(2))
            return {};
        code = m.captured(1);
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
    case RowProblem::DateInstead: return ImportText::tr("%1 berisi tanggal. Ketik ulang sebagai angka.").arg(first);
    case RowProblem::PriceTooLow: return ImportText::tr("%1 cuma %2. Ketik tanpa titik, misalnya 15000.").arg(first, second);
    case RowProblem::BarcodeOfPack: return ImportText::tr("Ini barcode %1 dari %2. Pakai kolom Harga kemasan.").arg(first, second);
    case RowProblem::ItemTwice: return ImportText::tr("Barangnya %1, sudah ada di baris %2.").arg(first, second);
    case RowProblem::TwoBarcodes: return ImportText::tr("Ada dua barcode di satu sel. Sisakan satu.");
    case RowProblem::ValueDiffers: return ImportText::tr("%1 beda dengan baris %2. Samakan dulu.").arg(first, second);
    case RowProblem::PricesApart: return ImportText::tr("%1 %2 terlalu jauh dari %3 %4. Cek keduanya.").arg(first, second, args.value(2), args.value(3));
    case RowProblem::StockOnce: return ImportText::tr("Stok awal cukup ditulis di baris %1, dalam %2.").arg(first, second);
    case RowProblem::CostOnce: return ImportText::tr("Harga modal cukup ditulis di baris %1, per %2.").arg(first, second);
    case RowProblem::FormulaFailed: return ImportText::tr("%1 berisi %2. Betulkan rumusnya di Excel.").arg(first, second);
    }
    return {};
}

QList<PriceChange> ImportRow::changes() const
{
    QList<PriceChange> list;
    for (const auto &unit : current) {
        for (const auto &wanted : draft.units) {
            if (unit.isBase == wanted.isBase && unit.price != wanted.price && (unit.isBase || nameKey(unit.name) == nameKey(wanted.name)))
                list << PriceChange{unit, wanted.price};
        }
    }
    return list;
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
    QStringList titles;
    for (const auto &cell : rows[0].cells)
        titles << titleKey(cell.text);
    // judul "Harga" yang digabung di atas Beli dan Jual
    const auto merged = [&](int at) {
        return titles.value(at + 1).isEmpty() && std::any_of(rows.begin() + 1, rows.end(), [at](const SheetRow &row) { return !row.cells.value(at + 1).text.trimmed().isEmpty(); });
    };
    QSet<int> used;
    // "Harga" hanya dipakai kalau tidak ada judul harga lain
    const auto unclear = [&](int at) {
        for (int i = 0; i < titles.size(); ++i) {
            if (i != at && !used.contains(i) && isAboutPrice(titles[i]))
                return true;
        }
        return merged(at);
    };
    for (const auto list : {&Titles::exact, &Titles::similar}) {
        for (int column = 0; column < ColumnCount; ++column) {
            if (place[column] >= 0)
                continue;
            QList<int> found;
            for (int i = 0; i < titles.size(); ++i) {
                if (!used.contains(i) && (kTitles[column].*list).contains(titles[i]))
                    found << i;
            }
            if (found.isEmpty() || (found.size() == 1 && titles[found[0]] == u"harga"_s && unclear(found[0])))
                continue;
            if (found.size() > 1)
                return {ErrorCode::ImportTitleTwice, {columnTitle(Column(column)), rows[0].cells[found[0]].text.simplified(), rows[0].cells[found[1]].text.simplified()}};
            place[column] = found[0];
            used << found[0];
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

    struct Owner
    {
        qint64 itemId = 0;
        QString pack;
    };
    QHash<QString, Item> byName;
    QHash<QString, Owner> byBarcode;
    QHash<qint64, QString> names;
    for (const auto &item : m_catalog.list(ItemFilter::All, {})) {
        byName.insert(nameKey(item.name), item);
        names.insert(item.id, item.name);
        for (const auto &unit : item.units) {
            if (!unit.barcode.isEmpty())
                byBarcode.insert(barcodeKey(unit.barcode), {item.id, unit.isBase ? QString() : unit.name});
        }
    }

    ImportPlan plan;
    for (int i = 0; i < titles.size(); ++i) {
        if (const auto title = rows[0].cells[i].text.simplified(); !title.isEmpty() && !used.contains(i))
            plan.unused << title;
    }
    const auto isTiny = [&](const SheetRow &row) { return place[Unit] >= 0 && QStringList{u"gram"_s, u"ml"_s}.contains(unitFor(kindOf(row.cells.value(place[Unit]).text), row.cells.value(place[Unit]).text)); };
    // satu salah ketik belum berarti seluruh filenya begitu
    int lost = 0, sound = 0;
    for (const auto &row : rows.sliced(1)) {
        for (const auto column : {Price, PackPrice}) {
            const auto cell = place[column] < 0 || isTiny(row) ? SheetText() : row.cells.value(place[column]);
            lost += lostThousands(cell);
            sound += (cell.number ? wholeFromNumber(cell.text) : parseRupiah(cell.text)).value_or(0) >= 1000;
        }
    }
    plan.shrunk = lost > sound;
    QList<ImportRow> newOnly; // masalah yang hanya penting untuk barang baru
    QStringList unitWritten;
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
            auto &target = column == Stock || column == Cost || column == Low || column == Barcode || column == PackBarcode ? stockPart : row;
            if (isFormulaError(cell(column).text))
                fail(target, RowProblem::FormulaFailed, {columnTitle(column), cell(column).text.trimmed()});
            else if (cell(column).date && column != Name && column != CategoryName && column != Kind && column != Unit && column != Pack)
                fail(target, RowProblem::DateInstead, {columnTitle(column)});
        }
        const bool tiny = isTiny(source);
        const auto money = [&](Column column, ImportRow &target) -> Rupiah {
            const auto written = cell(column);
            const auto amount = written.number ? wholeFromNumber(written.text) : parseRupiah(written.text);
            if (!amount || *amount < 0) {
                fail(target, RowProblem::PriceNotWhole, {columnTitle(column), written.text.trimmed()});
                return 0;
            }
            if (*amount > kMaxPrice)
                fail(target, RowProblem::PriceTooHigh, {columnTitle(column)});
            if (*amount > 0 && !tiny && *amount < (plan.shrunk ? 1000 : column == Cost ? 1 : 100))
                fail(stockPart, RowProblem::PriceTooLow, {columnTitle(column), formatRupiah(*amount)});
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
            if (isFormulaError(cell(column).text)) // sudah dicatat di atas
                return {};
            if (hasTwoBarcodes(cell(column).text)) {
                fail(stockPart, RowProblem::TwoBarcodes);
                return {};
            }
            const auto code = barcodeOf(cell(column));
            if (!code)
                fail(stockPart, RowProblem::BarcodeDamaged, {cell(column).text.trimmed()});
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
        if (filled(Kind) && !again) {
            const auto written = nameKey(cell(Kind).text);
            const auto known = std::find_if(std::begin(kKinds), std::end(kKinds), [&](const QStringList &words) { return words.contains(written); });
            if (known == std::end(kKinds))
                fail(row, RowProblem::KindUnknown, {cell(Kind).text.simplified()});
            else
                row.draft.kind = SellKind(known - std::begin(kKinds));
        } else if (!again) {
            row.draft.kind = kindOf(cell(Unit).text);
        }
        ItemUnit base{0, unitFor(row.draft.kind, cell(Unit).text).left(longest::kUnitName), 1000, true, 0, {}};
        if (base.name.isEmpty() && !again)
            fail(row, RowProblem::UnitUnknown, {cell(Unit).text.simplified()});
        if (filled(Price))
            base.price = money(Price, row);
        if (base.price == 0 && !again)
            fail(row, RowProblem::PriceMissing);
        if (filled(Cost))
            row.unitCost = money(Cost, stockPart);
        if (filled(Stock))
            row.stock = quantity(Stock);
        if (filled(Low))
            row.draft.lowQty = quantity(Low);
        if (!again && row.stock > 0 && !filled(Cost))
            fail(stockPart, RowProblem::CostMissing);
        base.barcode = barcode(Barcode);
        row.draft.units << base;
        const auto price = again ? plan.rows[*earlier].draft.units.first().price : base.price;
        // harga yang kehilangan ribuan terlihat dari pasangannya
        const auto compare = [&](Rupiah perUnit, Column column, Rupiah written) {
            const QStringList other{columnTitle(column), formatRupiah(written)}, selling{columnTitle(Price), formatRupiah(price)};
            if (tooFar(perUnit, price))
                fail(stockPart, written < 1000 ? RowProblem::PriceTooLow : RowProblem::PricesApart, other + selling);
            else if (tooFar(price, perUnit))
                fail(stockPart, RowProblem::PricesApart, selling + other);
        };
        if (!again)
            compare(row.unitCost, Cost, row.unitCost);

        std::optional<ItemUnit> more;
        if (pack) {
            more = ItemUnit{0, cell(Pack).text.simplified().left(longest::kUnitName), 0, false, filled(PackPrice) ? money(PackPrice, row) : 0, barcode(PackBarcode)};
            const auto size = cell(PackSize);
            more->factor = (size.number ? milliFromNumber(size.text) : parseQty(size.text, row.draft.kind)).value_or(0);
            if (more->name.isEmpty() || !filled(PackSize) || more->price == 0)
                fail(row, RowProblem::PackIncomplete);
            else if (more->factor <= 0 || more->factor == 1000 || more->factor > kMaxQty || (row.draft.kind == SellKind::Count && more->factor % 1000 != 0))
                fail(row, RowProblem::PackSizeWrong, {size.text.trimmed()});
            else
                compare(mulDivRound(more->price, 1000, more->factor), PackPrice, more->price);
        }

        // nama yang sama di baris berikutnya = kemasan lain dari barang itu
        if (again) {
            auto &target = plan.rows[*earlier];
            const auto first = target.draft.units.first();
            const auto earlierLine = QString::number(target.line);
            if (!pack) {
                row.problem.reset();
                fail(row, RowProblem::NameTwice, {earlierLine});
                plan.rows << row;
                newOnly << ImportRow();
                unitWritten << QString();
                continue;
            }
            // stok dan modalnya milik barangnya. modal per dus boleh ditulis, asal cocok dengan modal satuannya
            if (filled(Stock) && row.stock != target.stock)
                fail(stockPart, RowProblem::StockOnce, {earlierLine, first.name});
            const auto perUnit = more->factor > 0 ? mulDivRound(row.unitCost, 1000, more->factor) : 0;
            if (filled(Cost) && row.unitCost != target.unitCost && qAbs(perUnit - target.unitCost) * 10 > target.unitCost)
                fail(stockPart, RowProblem::CostOnce, {earlierLine, first.name});
            if (filled(Low) && row.draft.lowQty != target.draft.lowQty)
                fail(stockPart, RowProblem::ValueDiffers, {columnTitle(Low), earlierLine});
            if (base.price != 0 && base.price != first.price)
                fail(target, RowProblem::ValueDiffers, {columnTitle(Price), earlierLine});
            if (!base.barcode.isEmpty() && base.barcode != first.barcode)
                fail(target, RowProblem::ValueDiffers, {columnTitle(Barcode), earlierLine});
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
        unitWritten << nameKey(cell(Unit).text);
    }

    QHash<qint64, int> claimed;
    for (qsizetype r = 0; r < plan.rows.size(); ++r) {
        auto &row = plan.rows[r];
        if (row.problem)
            continue;
        const auto refuse = [&row](RowProblem problem, const QStringList &args) {
            if (row.problem)
                return;
            row.status = ImportRow::Status::Problem;
            row.problem = problem;
            row.args = args;
        };
        std::optional<Item> known;
        if (const auto it = byName.constFind(nameKey(row.draft.name)); it != byName.constEnd())
            known = *it;
        for (const auto &unit : row.draft.units) {
            const auto owner = unit.barcode.isEmpty() ? Owner() : byBarcode.value(barcodeKey(unit.barcode));
            if (owner.itemId == 0)
                continue;
            if (!known)
                known = byName.value(nameKey(names.value(owner.itemId)));
            if (known->id != owner.itemId)
                refuse(RowProblem::BarcodeTaken, {names.value(owner.itemId)});
            else if (unit.isBase && !owner.pack.isEmpty())
                refuse(RowProblem::BarcodeOfPack, {owner.pack, known->name});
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
        row.current = known->units;
        row.currentCost = known->hasCost ? known->averageCost : 0;
        if (const int at = claimed.value(known->id)) {
            refuse(RowProblem::ItemTwice, {known->name, QString::number(at)});
            continue;
        }
        const auto unitNow = nameKey(known->base().name);
        if (!unitWritten[r].isEmpty() && unitNow != unitWritten[r] && unitNow != nameKey(row.draft.units.first().name)) {
            refuse(RowProblem::UnitDiffers, {known->base().name});
            continue;
        }
        const auto collapsed = [](Rupiah now, Rupiah wanted) { return wanted <= now / 100; };
        if (collapsed(known->base().price, row.draft.units.first().price))
            refuse(RowProblem::PriceTooLow, {columnTitle(Price), formatRupiah(row.draft.units.first().price)});
        for (const auto &wanted : row.draft.units) {
            if (wanted.isBase || row.problem)
                continue;
            const auto same = std::find_if(known->units.begin(), known->units.end(), [&](const ItemUnit &unit) { return !unit.isBase && nameKey(unit.name) == nameKey(wanted.name); });
            if (same == known->units.end())
                refuse(RowProblem::PackUnknown, {wanted.name});
            else if (same->factor != wanted.factor)
                refuse(RowProblem::PackDiffers, {wanted.name, formatQty(same->factor) + u' ' + known->base().name});
            else if (collapsed(same->price, wanted.price))
                refuse(RowProblem::PriceTooLow, {columnTitle(PackPrice), formatRupiah(wanted.price)});
        }
        if (!row.problem)
            claimed.insert(known->id, row.line);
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
        if (row.status == ImportRow::Status::Problem || (row.status == ImportRow::Status::Existing && (existing == ExistingItems::Skip || row.changes().isEmpty())))
            continue;
        const auto failed = [&row](const Error &error) -> Error { return {ErrorCode::ImportRowFailed, {QString::number(row.line), row.draft.name, errorText(error)}, error.detail}; };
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
                return failed(saved.error());
            ++result.updated;
            continue;
        }
        auto draft = row.draft;
        auto &category = categories[nameKey(row.category)];
        if (category == 0) {
            const auto made = m_catalog.saveCategory({0, row.category, sort % 8, sort}, actor);
            if (!made.ok())
                return failed(made.error());
            category = made.value();
            ++sort;
        }
        draft.categoryId = category;
        const auto id = m_catalog.saveItem(draft, actor);
        if (!id.ok())
            return failed(id.error());
        if (row.stock > 0) {
            const auto moved = applyMove(m_db, m_clock, {id.value(), MoveKind::In, row.stock, mulDivRound(row.unitCost, row.stock, 1000), {}, {}, ImportText::tr("Impor")}, actor);
            if (!moved.ok())
                return failed(moved.error());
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
