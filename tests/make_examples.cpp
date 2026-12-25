// make_examples <folder>
#include "core/exportfile.h"
#include "core/reporttables.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>

using namespace ks;
using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    SheetTable table{u"Barang"_s, itemHeaders(), {}};
    const auto add = [&table](const char *name, const char *category, const char *kind, const char *unit, Rupiah cost, Rupiah price, Milli stock, const char *barcode, Milli low,
                              const char *pack = "", Milli size = 0, Rupiah packPrice = 0, const char *packBarcode = "") {
        const auto text = [](const char *value) { return *value ? Cell::of(QString::fromUtf8(value)) : Cell(); };
        QList<Cell> row{text(name), text(category), text(kind), text(unit), Cell::money(cost), Cell::money(price), Cell::quantity(stock), text(barcode), Cell::quantity(low)};
        if (*pack)
            row << text(pack) << Cell::quantity(size) << Cell::money(packPrice) << text(packBarcode);
        table.rows << row;
    };
    add("Beras pandan", "Sembako", "Timbangan", "kg", 13'200, 15'000, 50'000, "", 10'000, "karung", 25'000, 360'000);
    add("Telur ayam", "Sembako", "Timbangan", "kg", 27'000, 30'000, 12'500, "", 5'000);
    add("Minyak curah", "Sembako", "Takaran", "liter", 15'500, 17'500, 20'000, "", 5'000);
    add("Mi instan goreng", "Sembako", "Hitungan", "pcs", 2'950, 3'500, 80'000, "8990000001280", 40'000, "dus", 40'000, 128'000, "18990000001287");
    add("Air mineral 600 ml", "Minuman", "Hitungan", "botol", 2'400, 3'500, 48'000, "8990000001495", 24'000, "dus", 24'000, 72'000);
    add("Teh celup 25", "Minuman", "Hitungan", "kotak", 5'200, 6'500, 18'000, "8990000001358", 6'000);
    add("Kopi sachet", "Minuman", "Hitungan", "pcs", 1'300, 1'600, 60'000, "8990000001426", 20'000, "renceng", 10'000, 15'000);
    add("Biskuit kelapa", "Jajanan", "Hitungan", "pcs", 7'300, 8'500, 15'000, "8990000002331", 6'000);
    add("Kerupuk bungkus", "Jajanan", "Hitungan", "pcs", 750, 1'000, 40'000, "", 20'000);
    add("Sabun mandi", "Kebersihan", "Hitungan", "pcs", 3'700, 4'500, 24'000, "8990000001914", 10'000);
    add("Deterjen 800 g", "Kebersihan", "Hitungan", "pcs", 18'600, 21'000, 9'000, "8990000001983", 5'000);
    add("Gas 3 kg", "Lainnya", "Hitungan", "tabung", 19'500, 22'000, 6'000, "", 4'000);

    const QDir folder(QString::fromLocal8Bit(argc > 1 ? argv[1] : "."));
    const auto save = [&folder](const QString &name, const QByteArray &content) {
        QFile file(folder.filePath(name));
        return file.open(QIODevice::WriteOnly) && file.write(content) == content.size();
    };
    return save(u"contoh-barang.xlsx"_s, toXlsx({table}).value()) && save(u"contoh-barang.csv"_s, toCsv(table, {})) ? 0 : 1;
}
