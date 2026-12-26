#include "core/exportfile.h"
#include "core/importfile.h"
#include "core/itemimport.h"
#include "core/numbertext.h"
#include "core/reporttables.h"
#include "core/zipfile.h"
#include "support.h"

#include <QCoreApplication>
#include <QElapsedTimer>
#include <QTest>
#include <QTranslator>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

using Status = ImportRow::Status;

ErrorCode codeOf(const auto &result)
{
    return result.ok() ? ErrorCode::Count : result.error().code;
}

SheetText number(const QString &text)
{
    return {text, true};
}

struct Importer : Shop
{
    ImportPlan plan(const QStringList &headers, const QList<QList<SheetText>> &lines)
    {
        QList<SheetRow> rows{{1, {}}};
        for (const auto &header : headers)
            rows[0].cells << SheetText{header};
        for (int i = 0; i < lines.size(); ++i)
            rows << SheetRow{i + 2, lines[i]};
        return service.plan(rows).value();
    }
    ImportRow one(const QStringList &headers, const QList<SheetText> &cells) { return plan(headers, {cells}).rows.value(0); }

    ImportService service{*db, clock, *catalog, *auth};
};

const QStringList kPrice{u"Nama"_s, u"Harga jual"_s};
const QStringList kCode{u"Nama"_s, u"Harga jual"_s, u"Barcode"_s};
const QStringList kQty{u"Nama"_s, u"Harga jual"_s, u"Cara jual"_s, u"Stok awal"_s, u"Harga modal"_s};
const QStringList kPack{u"Nama"_s, u"Harga jual"_s, u"Kemasan"_s, u"Isi kemasan"_s, u"Harga kemasan"_s, u"Barcode kemasan"_s};

QByteArray sheetXml(const QByteArray &rows)
{
    return "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\"><sheetData>" + rows + "</sheetData></worksheet>";
}

QByteArray workbook(const QByteArray &sheets, const QList<ZipEntry> &more, const QByteArray &activeTab = {})
{
    const QByteArray office = "http://schemas.openxmlformats.org/officeDocument/2006/relationships";
    QList<ZipEntry> files{{u"xl/workbook.xml"_s, "<workbook xmlns:r=\"" + office + "\"><bookViews><workbookView activeTab=\"" + activeTab + "\"/></bookViews><sheets>" + sheets + "</sheets></workbook>"},
                          {u"xl/_rels/workbook.xml.rels"_s, "<Relationships><Relationship Id=\"rId1\" Type=\"" + office + "/worksheet\" Target=\"worksheets/sheet1.xml\"/>"
                                                            "<Relationship Id=\"rId2\" Type=\"" + office + "/worksheet\" Target=\"/xl/worksheets/sheet2.xml\"/></Relationships>"}};
    return writeZip(files + more).value();
}

QStringList texts(const SheetRow &row)
{
    QStringList list;
    for (const auto &cell : row.cells)
        list << cell.text;
    return list;
}

} // namespace

class TstImport : public QObject
{
    Q_OBJECT
private slots:
    void angkaExcel()
    {
        QCOMPARE(wholeFromNumber(u"3500"), 3500);
        QCOMPARE(wholeFromNumber(u"3500.0"), 3500);
        QCOMPARE(wholeFromNumber(u"3.5E3"), 3500);
        QCOMPARE(wholeFromNumber(u"3500.0000000000005"), 3500);
        QCOMPARE(wholeFromNumber(u"3499.9999999999995"), 3500);
        QCOMPARE(wholeFromNumber(u"-20"), -20);
        QCOMPARE(wholeFromNumber(u"0"), 0);
        QCOMPARE(wholeFromNumber(u"8.99000000128E12"), 8990000001280);
        QCOMPARE(milliFromNumber(u"0.30000000000000004"), 300);
        QCOMPARE(milliFromNumber(u"12.5"), 12'500);
        QCOMPARE(milliFromNumber(u"1E-3"), 1);
        for (const auto &text : {u"3.5"_s, u"3.125"_s, u""_s, u"abc"_s, u"1E400"_s, u"1.2.3"_s, u"1E"_s, u"--1"_s, u"99999999999999999999"_s})
            QVERIFY2(!wholeFromNumber(text), qPrintable(text));
        QVERIFY(!milliFromNumber(u"0.0005"));
    }

    void hargaDariTeks_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<qint64>("price");
        for (const auto &text : {u"3.500"_s, u"3,500"_s, u"3500"_s, u"Rp 3.500"_s, u" 3500 "_s})
            QTest::newRow(qPrintable(text)) << text << qint64(3500);
        for (const auto &text : {u"3.500,00"_s, u"3,5"_s, u"abc"_s, u"-3500"_s})
            QTest::newRow(qPrintable(text)) << text << qint64(0);
    }

    void hargaDariTeks()
    {
        QFETCH(QString, text);
        QFETCH(qint64, price);
        Importer shop;
        const auto row = shop.one(kPrice, {{u"Mi"_s}, {text}});
        if (price > 0) {
            QCOMPARE(row.status, Status::New);
            QCOMPARE(row.draft.units.first().price, price);
        } else {
            QCOMPARE(row.problem, RowProblem::PriceNotWhole);
            QVERIFY(rowProblemText(*row.problem, row.args).contains(text));
        }
    }

    void hargaDariAngkaExcel()
    {
        Importer shop;
        for (const auto &text : {u"3500"_s, u"3500.0"_s, u"3.5E3"_s, u"3500.0000000000005"_s})
            QCOMPARE(shop.one(kPrice, {{u"Mi"_s}, number(text)}).draft.units.first().price, 3500);
        for (const auto &text : {u"3.5"_s, u"3.125"_s, u"-3500"_s})
            QCOMPARE(shop.one(kPrice, {{u"Mi"_s}, number(text)}).problem, RowProblem::PriceNotWhole);
        QCOMPARE(shop.one(kPrice, {{u"Mi"_s}, number(u"0"_s)}).problem, RowProblem::PriceMissing);
        QCOMPARE(shop.one(kPrice, {{u"Mi"_s}, {}}).problem, RowProblem::PriceMissing);
        QCOMPARE(shop.one(kPrice, {{u"Mi"_s}, number(u"1000000000"_s)}).problem, RowProblem::PriceTooHigh);
    }

    void barcode_data()
    {
        QTest::addColumn<QString>("text");
        QTest::addColumn<bool>("isNumber");
        QTest::addColumn<QString>("code");
        QTest::newRow("teks") << u"8990000001280"_s << false << u"8990000001280"_s;
        QTest::newRow("spasi") << u" 899 0000 001280 "_s << false << u"8990000001280"_s;
        QTest::newRow("angka") << u"8990000001280"_s << true << u"8990000001280"_s;
        QTest::newRow("google") << u"8.99000000128E12"_s << true << u"8990000001280"_s;
        QTest::newRow("nol depan hilang") << u"12345678905"_s << true << u"012345678905"_s;
        QTest::newRow("kode toko 7 angka") << u"2000008"_s << true << u"2000008"_s;
        QTest::newRow("dua desimal, Indonesia") << u"8990000001280,00"_s << false << u"8990000001280"_s;
        QTest::newRow("dua desimal, Inggris") << u"8990000001280.00"_s << false << u"8990000001280"_s;
        QTest::newRow("titik ribuan") << u"8.990.000.001.280"_s << false << u"8990000001280"_s;
        QTest::newRow("kutip di depan") << u"'8990000001280"_s << false << u"8990000001280"_s;
        QTest::newRow("rumus teks") << u"=\"8990000001280\""_s << false << u"8990000001280"_s;
        QTest::newRow("huruf tak kelihatan") << u"8990000001280\u200B"_s << false << u"8990000001280"_s;
        QTest::newRow("ilmiah tanpa koma") << u"9E+12"_s << false << QString();
        QTest::newRow("kode bertitik") << u"12.5"_s << false << u"12.5"_s;
        QTest::newRow("huruf") << u"ABC-123"_s << false << u"ABC-123"_s;
        QTest::newRow("excel indonesia") << u"8,99E+12"_s << false << QString();
        QTest::newRow("excel inggris") << u"8.99E+12"_s << false << QString();
        QTest::newRow("14 angka") << u"18990000001280"_s << true << u"18990000001280"_s;
        QTest::newRow("16 angka") << u"1234567890123450"_s << true << QString();
        QTest::newRow("19 angka") << u"8.99000000128E+18"_s << true << QString();
        QTest::newRow("pecahan") << u"12.5"_s << true << QString();
        QTest::newRow("terlalu panjang") << QString(49, u'1') << false << QString();
    }

    void barcode()
    {
        QFETCH(QString, text);
        QFETCH(bool, isNumber);
        QFETCH(QString, code);
        Importer shop;
        const auto row = shop.one(kCode, {{u"Mi"_s}, {u"3500"_s}, {text, isNumber}});
        if (code.isEmpty())
            QCOMPARE(row.problem, RowProblem::BarcodeDamaged);
        else
            QCOMPARE(row.draft.units.first().barcode, code);
    }

    void duaBarcodeSatuSel()
    {
        Importer shop;
        for (const auto &between : {u","_s, u" "_s, u"\n"_s, u" / "_s, u"/"_s, u"; "_s}) {
            const auto row = shop.one(kCode, {{u"Sabun"_s}, {u"12000"_s}, {u"8990000001297"_s + between + u"8990000001303"_s}});
            QCOMPARE(row.problem, RowProblem::TwoBarcodes);
        }
        QCOMPARE(shop.one(kCode, {{u"Sabun"_s}, {u"12000"_s}, {u"8990000001297 (baru)"_s}}).status, Status::New);
    }

    void barcodeKosong()
    {
        Importer shop;
        for (const auto &nothing : {u"-"_s, u"0"_s, u"'"_s, u" - "_s}) {
            const auto plan = shop.plan(kCode, {{{u"A"_s}, {u"500"_s}, {nothing}}, {{u"B"_s}, {u"500"_s}, {nothing}}});
            QCOMPARE(plan.count(Status::New), 2);
            QVERIFY(plan.rows[0].draft.units.first().barcode.isEmpty());
        }
    }

    // "Harga" bisa harga beli, jadi baru dipakai kalau tidak ada yang lebih jelas
    void judulHarga()
    {
        Importer shop;
        const auto price = [&](const QStringList &headers) { return shop.one(headers, {{u"Beras"_s}, {u"66000"_s}, {u"72000"_s}}); };
        QCOMPARE(price({u"Nama"_s, u"Harga"_s, u"Harga jual"_s}).draft.units.first().price, 72'000);
        QCOMPARE(price({u"Nama"_s, u"Harga"_s, u"Stok minimum"_s}).draft.units.first().price, 66'000);
        const auto both = price({u"Nama barang"_s, u"Harga Beli (Rp)"_s, u"Harga *"_s});
        QCOMPARE(both.draft.units.first().price, 72'000);
        QCOMPARE(both.unitCost, 66'000);
        QCOMPARE(price({u"nama produk"_s, u"HPP"_s, u"Harga Jual:"_s}).unitCost, 66'000);

        // judul "Harga" digabung di atas Beli dan Jual
        const QList<SheetRow> merged{{1, {{u"Nama"_s}, {u"Harga"_s}, {}, {u"Kategori"_s}}}, {2, {{}, {u"Beli"_s}, {u"Jual"_s}}}, {3, {{u"Beras"_s}, {u"66000"_s}, {u"72000"_s}}}};
        const auto refused = shop.service.plan(merged);
        QCOMPARE(codeOf(refused), ErrorCode::ImportColumns);
        QCOMPARE(refused.error().args, QStringList{u"Harga jual"_s});
    }

    // "Harga (Beli)" dan "Harga (Jual)" itu dua kolom yang beda
    void judulBerkurung()
    {
        Importer shop;
        const auto read = [&](const QStringList &titles) { return shop.service.plan({{1, {{titles[0]}, {titles[1]}, {titles[2]}}}, {2, {{u"Beras"_s}, {u"13800"_s}, {u"16000"_s}}}}); };
        const auto both = read({u"Nama"_s, u"Harga (Beli)"_s, u"Harga (Jual)"_s});
        QVERIFY(both.ok());
        QCOMPARE(both.value().rows[0].draft.units.first().price, 16'000);
        QCOMPARE(both.value().rows[0].unitCost, 13'800);
        const auto pack = read({u"Nama"_s, u"Harga Jual (dus)"_s, u"Harga Jual (pcs)"_s});
        QVERIFY(pack.ok());
        QCOMPARE(pack.value().rows[0].draft.units.first().price, 16'000);
        QCOMPARE(pack.value().unused, QStringList{u"Harga Jual (dus)"_s});
        QCOMPARE(read({u"Nama (wajib)"_s, u"Catatan (opsional)"_s, u"Harga Jual (Rp) *"_s}).value().rows[0].draft.units.first().price, 16'000);
        QCOMPARE(codeOf(read({u"Nama"_s, u"Harga Jual (Lama)"_s, u"Harga Jual (Baru)"_s})), ErrorCode::ImportColumns);
        QCOMPARE(codeOf(read({u"Nama"_s, u"Harga"_s, u"Harga Jual Ecer"_s})), ErrorCode::ImportColumns);
        QCOMPARE(read({u"Nama"_s, u"Terjual"_s, u"Harga"_s}).value().rows[0].draft.units.first().price, 16'000);
        QCOMPARE(read({u"Name"_s, u"Buying price"_s, u"Selling price"_s}).value().rows[0].draft.units.first().price, 16'000);
        QCOMPARE(codeOf(read({u"Nama"_s, u"Harga"_s, u"Harga"_s})), ErrorCode::ImportTitleTwice);
    }

    void judulKembar_ditolak()
    {
        Importer shop;
        const auto twice = shop.service.plan({{1, {{u"Produk"_s}, {u"Nama Barang"_s}, {u"Harga jual"_s}}}, {2, {{u"Indofood"_s}, {u"Mi goreng"_s}, {u"3500"_s}}}});
        QCOMPARE(codeOf(twice), ErrorCode::ImportTitleTwice);
        QCOMPARE(twice.error().args, (QStringList{u"Nama"_s, u"Produk"_s, u"Nama Barang"_s}));
        QCOMPARE(codeOf(shop.service.plan({{1, {{u"Nama"_s}, {u"Harga jual"_s}, {u"Price"_s}}}, {2, {{u"Mi"_s}, {u"3500"_s}, {u"3600"_s}}}})), ErrorCode::ImportTitleTwice);
        QCOMPARE(shop.plan({u"Nama"_s, u"Produk"_s, u"Harga jual"_s}, {{{u"Mi goreng"_s}, {u"Indofood"_s}, {u"3500"_s}}}).rows[0].draft.name, u"Mi goreng"_s);
    }

    void kolomTidakDipakai()
    {
        Importer shop;
        const auto plan = shop.plan({u"Nama"_s, u"Kode Barcode"_s, u"Harga"_s, u"Harga jual"_s, u" Rak "_s, {}, u"Jumlah"_s}, {{{u"Kecap"_s}, {u"8990000001280"_s}, {u"9000"_s}, {u"11000"_s}, {u"A1"_s}, {}, {u"24"_s}}});
        QCOMPARE(plan.unused, (QStringList{u"Harga"_s, u"Rak"_s, u"Jumlah"_s}));
        QCOMPARE(plan.rows[0].draft.units.first().barcode, u"8990000001280"_s);
        QVERIFY(shop.plan(kPrice, {{{u"Kecap"_s}, {u"9000"_s}}}).unused.isEmpty());
    }

    // 15.000 di Excel berbahasa Inggris jadi angka 15
    void ribuanHilang()
    {
        Importer shop;
        shop.seedMockItems();
        const auto prices = [&](const QStringList &values) {
            QList<QList<SheetText>> lines;
            for (int i = 0; i < values.size(); ++i)
                lines << QList<SheetText>{{u"Baru %1"_s.arg(i)}, number(values[i])};
            QList<std::optional<RowProblem>> problems;
            for (const auto &row : shop.plan(kPrice, lines).rows)
                problems << row.problem;
            return problems;
        };
        const std::optional<RowProblem> fine, low = RowProblem::PriceTooLow, broken = RowProblem::PriceNotWhole;
        QCOMPARE(prices({u"150"_s, u"500"_s, u"15000"_s}), (QList{fine, fine, fine}));
        QCOMPARE(prices({u"3.5"_s, u"15"_s, u"150"_s, u"15000"_s}), (QList{broken, low, low, fine}));
        QCOMPARE(prices({u"2.9550000000000001"_s, u"500"_s}), (QList{broken, low}));
        QCOMPARE(prices({u"2395.8333333333335"_s, u"500"_s}), (QList{broken, fine}));
        QCOMPARE(prices({u"3.5"_s, u"500"_s, u"1000"_s, u"2000"_s}), (QList{broken, fine, fine, fine}));
        QCOMPARE(shop.one(kPrice, {{u"Permen"_s}, {u"15"_s}}).args, (QStringList{u"Harga jual"_s, u"15"_s}));

        const QStringList headers{u"Nama"_s, u"Harga jual"_s, u"Satuan"_s, u"Harga modal"_s};
        QCOMPARE(shop.one(headers, {{u"Vanili"_s}, {u"15"_s}, {u"gram"_s}, {u"12"_s}}).status, Status::New);
        QCOMPARE(shop.one(headers, {{u"Permen"_s}, {u"100"_s}, {u"pcs"_s}, {u"80"_s}}).status, Status::New);
        QCOMPARE(shop.one(kPrice, {{u"Beras ramos"_s}, {u"150"_s}}).problem, low);
        QCOMPARE(shop.one(kPrice, {{u"Beras ramos"_s}, {u"1500"_s}}).status, Status::Existing);
    }

    // modal 13 dan dus Rp125 terlihat salah dari harga jualnya sendiri
    void modalDanKemasan_ribuanHilang()
    {
        Importer shop;
        shop.seedMockItems();
        const QStringList headers{u"Nama"_s, u"Harga jual"_s, u"Harga modal"_s, u"Kemasan"_s, u"Isi kemasan"_s, u"Harga kemasan"_s};
        const auto low = [&](const QList<SheetText> &cells, const QString &column) {
            const auto row = shop.one(headers, cells);
            return row.problem == RowProblem::PriceTooLow && row.args.value(0) == column;
        };
        QVERIFY(low({{u"Beras 1 kg"_s}, {u"15000"_s}, {u"13"_s}}, u"Harga modal"_s));
        QVERIFY(low({{u"Kecap"_s}, {u"11000"_s}, {u"9000"_s}, {u"dus"_s}, {u"12"_s}, {u"125"_s}}, u"Harga kemasan"_s));
        QVERIFY(low({{u"Teh celup"_s}, {u"6500"_s}, {u"5200"_s}, {u"dus"_s}, {u"48"_s}, {u"295"_s}}, u"Harga kemasan"_s));
        QCOMPARE(shop.one(headers, {{u"Beras 25 kg"_s}, {u"340"_s}, {u"290000"_s}}).problem, RowProblem::PricesApart);
        const auto second = shop.plan(headers, {{{u"Kecap"_s}, {u"11000"_s}, {u"9000"_s}}, {{u"Kecap"_s}, {}, {}, {u"dus"_s}, {u"12"_s}, {u"125"_s}}}).rows;
        QCOMPARE(second.size(), 1);
        QCOMPARE(second[0].problem, RowProblem::PriceTooLow);
        QCOMPARE(second[0].line, 3);
        QCOMPARE(shop.one(headers, {{u"Es kristal"_s}, {u"1000"_s}, {u"100"_s}, {u"termos"_s}, {u"20"_s}, {u"15000"_s}}).status, Status::New);
        QCOMPARE(shop.one(headers, {{u"Galon isi ulang air"_s}, {u"6000"_s}, {u"500"_s}}).status, Status::New);
        QCOMPARE(shop.one(headers, {{u"Mi goreng instan"_s}, {u"3600"_s}, {u"3"_s}}).status, Status::Existing);
        QVERIFY(shop.plan(kPrice, {{{u"A"_s}, number(u"15"_s)}, {{u"B"_s}, number(u"3.5"_s)}}).shrunk);
        QVERIFY(!shop.plan(kPrice, {{{u"A"_s}, number(u"15"_s)}, {{u"B"_s}, number(u"3500"_s)}}).shrunk);
    }

    // modal ditulis per dus: yang perlu dicek dua-duanya, bukan cuma harga jualnya
    void modalPerDus()
    {
        Importer shop;
        const QStringList headers{u"Nama"_s, u"Satuan"_s, u"Harga modal"_s, u"Harga jual"_s, u"Stok awal"_s, u"Kemasan"_s, u"Isi kemasan"_s, u"Harga kemasan"_s};
        const auto coffee = [&](const QString &perBox) {
            return shop.plan(headers, {{{u"Kopi sachet"_s}, {u"sachet"_s}, {u"1200"_s}, {u"1500"_s}, {u"240"_s}, {u"renceng"_s}, {u"10"_s}, {u"14000"_s}},
                                       {{u"Kopi sachet"_s}, {}, {perBox}, {}, {}, {u"dus"_s}, {u"120"_s}, {u"165000"_s}}}).rows.value(0);
        };
        for (const auto &fits : {u"144000"_s, u"150000"_s, u"1200"_s}) {
            QCOMPARE(coffee(fits).status, Status::New);
            QCOMPARE(coffee(fits).unitCost, 1200);
        }
        QCOMPARE(coffee(u"200000"_s).problem, RowProblem::CostOnce);
        QCOMPARE(coffee(u"200000"_s).args, (QStringList{u"2"_s, u"sachet"_s}));
        const auto soap = shop.one(headers, {{u"Sabun batang"_s}, {u"pcs"_s}, {u"266400"_s}, {u"4500"_s}, {u"72"_s}, {}, {}, {}});
        QCOMPARE(soap.problem, RowProblem::PricesApart);
        QCOMPARE(rowProblemText(*soap.problem, soap.args), u"Harga jual 4.500 terlalu jauh dari Harga modal 266.400. Cek keduanya."_s);
        QCOMPARE(shop.one(headers, {{u"Cabai rawit"_s}, {u"gram"_s}, {u"45000"_s}, {u"60"_s}, {u"3000"_s}, {}, {}, {}}).problem, RowProblem::PricesApart);
    }

    void satuanDiBarisKemasan_diabaikan()
    {
        Importer shop;
        const auto rows = shop.plan({u"Nama"_s, u"Harga jual"_s, u"Satuan"_s, u"Kemasan"_s, u"Isi kemasan"_s, u"Harga kemasan"_s},
                                    {{{u"Beras"_s}, {u"15000"_s}, {u"kg"_s}, {u"sak kecil"_s}, {u"5"_s}, {u"73000"_s}}, {{u"Beras"_s}, {}, {u"karung"_s}, {u"karung"_s}, {u"25"_s}, {u"360000"_s}}}).rows;
        QCOMPARE(rows.size(), 1);
        QCOMPARE(rows[0].status, Status::New);
        QCOMPARE(rows[0].draft.units.size(), 3);
    }

    // 15 pcs di baris pertama dan 10 dus di baris berikutnya
    void stokDiBarisKemasan_tidakHilang()
    {
        Importer shop;
        shop.seedMockItems();
        const QStringList headers{u"Nama"_s, u"Harga jual"_s, u"Harga modal"_s, u"Stok awal"_s, u"Kemasan"_s, u"Isi kemasan"_s, u"Harga kemasan"_s};
        const auto read = [&](const QString &name, const QString &first, const QString &second) {
            const auto rows = shop.plan(headers, {{{name}, {u"3500"_s}, {u"2950"_s}, {first}, {u"renteng"_s}, {u"5"_s}, {u"17000"_s}}, {{name}, {}, {}, {second}, {u"dus"_s}, {u"40"_s}, {u"128000"_s}}}).rows;
            return rows.size() == 1 ? rows[0] : ImportRow();
        };
        for (const auto &first : {u"15"_s, QString()}) {
            const auto row = read(u"Mi rebus"_s, first, u"10"_s);
            QCOMPARE(row.problem, RowProblem::StockOnce);
            QCOMPARE(row.args, (QStringList{u"2"_s, u"pcs"_s}));
            QCOMPARE(row.line, 3);
        }
        QCOMPARE(read(u"Mi rebus"_s, u"96"_s, {}).stock, 96'000);
        const auto same = read(u"Mi rebus"_s, u"96"_s, u"96"_s);
        QCOMPARE(same.status, Status::New);
        QCOMPARE(same.stock, 96'000);
    }

    // plastik Rp50 yang sudah ada tidak boleh ditolak dari ekspor aplikasi sendiri
    void hargaKecil_barangLama()
    {
        Importer shop;
        const auto id = shop.catalog->saveItem({{}, u"Plastik kecil"_s, shop.category(u"Sembako"_s), SellKind::Count, 0, {{0, u"pcs"_s, 1000, true, 50, {}}}}, shop.owner());
        QVERIFY(id.ok());
        QCOMPARE(shop.one(kPrice, {{u"Plastik kecil"_s}, {u"50"_s}}).status, Status::Existing);
        QCOMPARE(shop.one(kPrice, {{u"Plastik kecil"_s}, {u"75"_s}}).status, Status::Existing);
        QCOMPARE(shop.one(kPrice, {{u"Plastik besar"_s}, {u"50"_s}}).problem, RowProblem::PriceTooLow);
    }

    void tulisanSatuan()
    {
        Importer shop;
        const QStringList headers{u"Nama"_s, u"Harga jual"_s, u"Satuan"_s, u"Cara jual"_s};
        const auto read = [&](const QString &unit) { return shop.one(headers, {{u"X"_s}, {u"15000"_s}, {unit}, {}}).draft; };
        for (const auto &unit : {u"Kg."_s, u"kgs"_s, u"/kg"_s, u"per kg"_s, u"KG"_s}) {
            QCOMPARE(read(unit).kind, SellKind::Weight);
            QCOMPARE(read(unit).units.first().name, u"kg"_s);
        }
        for (const auto &unit : {u"lt"_s, u"Lt."_s, u"per liter"_s}) {
            QCOMPARE(read(unit).kind, SellKind::Volume);
            QCOMPARE(read(unit).units.first().name, u"liter"_s);
        }
        QCOMPARE(read(u"Pcs."_s).units.first().name, u"Pcs"_s);
        QVERIFY(shop.service.save(shop.plan(headers, {{{u"Minyak"_s}, {u"15000"_s}, {u"ltr"_s}, {u"Hitungan"_s}}}), ExistingItems::Skip, shop.owner()).ok());
        QCOMPARE(shop.one(headers, {{u"Minyak"_s}, {u"16000"_s}, {u"ltr"_s}, {}}).status, Status::Existing);
        QCOMPARE(shop.one(headers, {{u"Minyak"_s}, {u"16000"_s}, {u"botol"_s}, {}}).problem, RowProblem::UnitDiffers);
    }

    void satuanMenentukanCaraJual()
    {
        Importer shop;
        const QStringList headers{u"Nama"_s, u"Harga jual"_s, u"Satuan"_s, u"Cara jual"_s, u"Stok awal"_s, u"Harga modal"_s};
        const auto kind = [&](const QString &unit, const QString &written = {}) { return shop.one(headers, {{u"X"_s}, {u"15000"_s}, {unit}, {written}, {}, {}}).draft.kind; };
        for (const auto &unit : {u"kg"_s, u"Kilo"_s, u"ons"_s, u"GR"_s})
            QCOMPARE(kind(unit), SellKind::Weight);
        for (const auto &unit : {u"liter"_s, u"Ltr"_s, u"ml"_s})
            QCOMPARE(kind(unit), SellKind::Volume);
        for (const auto &unit : {QString(), u"pcs"_s, u"karung"_s})
            QCOMPARE(kind(unit), SellKind::Count);
        QCOMPARE(kind(u"kg"_s, u"Hitungan"_s), SellKind::Count);
        const auto eggs = shop.one(headers, {{u"Telur"_s}, {u"30000"_s}, {u"kg"_s}, {}, {u"12,5"_s}, {u"27000"_s}});
        QCOMPARE(eggs.status, Status::New);
        QCOMPARE(eggs.stock, 12'500);
    }

    void barcodeKemasan_bukanHargaPcs()
    {
        for (const QByteArray &file : {QByteArray("Nama;Barcode;Harga jual\nIndomie 1 dus;18990000001280;130000\n"), QByteArray("Nama;Barcode;Harga jual\nMi goreng instan;18990000001280;130000\n"),
                                       QByteArray("Nama;Satuan;Barcode;Harga jual\nMi goreng 1 dus;pcs;18990000001280;130000\n")}) {
            Importer shop;
            shop.seedMockItems();
            const auto plan = shop.service.plan(readSheet(file, u"a.csv"_s).value()).value();
            QCOMPARE(plan.rows[0].problem, RowProblem::BarcodeOfPack);
            QCOMPARE(plan.rows[0].args, (QStringList{u"dus"_s, u"Mi goreng instan"_s}));
            QVERIFY(shop.service.save(plan, ExistingItems::UpdatePrice, shop.owner()).ok());
            QCOMPARE(shop.catalog->item(shop.id("mi"))->base().price, 3500);
        }
    }

    void duaBarisSatuBarang()
    {
        Importer shop;
        shop.seedMockItems();
        const auto plan = shop.plan(kCode, {{{u"Mi goreng instan"_s}, {u"3600"_s}, {}}, {{u"Indomie goreng"_s}, {u"3700"_s}, {u"8990000001280"_s}}});
        QCOMPARE(plan.rows[0].status, Status::Existing);
        QCOMPARE(plan.rows[1].problem, RowProblem::ItemTwice);
        QCOMPARE(plan.rows[1].args, (QStringList{u"Mi goreng instan"_s, u"2"_s}));
    }

    void susunanBebas()
    {
        Importer shop;
        const auto row = shop.one({u"PRICE"_s, u"Warna"_s, u" sold  by "_s, u"name"_s, u"Unit"_s}, {{u"15000"_s}, {u"merah"_s}, {u"By weight"_s}, {u"Beras"_s}, {u"KG"_s}});
        QCOMPARE(row.status, Status::New);
        QCOMPARE(row.draft.name, u"Beras"_s);
        QCOMPARE(row.draft.kind, SellKind::Weight);
        QCOMPARE(row.draft.units.first().name, u"kg"_s);
        QCOMPARE(row.draft.units.first().price, 15'000);
    }

    void isianKosong()
    {
        Importer shop;
        const auto plain = shop.one(kPrice, {{u"  Mi   goreng "_s}, {u"3500"_s}});
        QCOMPARE(plain.draft.name, u"Mi goreng"_s);
        QCOMPARE(plain.category, u"Lainnya"_s);
        QCOMPARE(plain.draft.kind, SellKind::Count);
        QCOMPARE(plain.draft.units.first().name, u"pcs"_s);
        QCOMPARE(plain.draft.lowQty, 0);
        const QStringList kinds{u"Nama"_s, u"Harga jual"_s, u"Cara jual"_s};
        QCOMPARE(shop.one(kinds, {{u"A"_s}, {u"1000"_s}, {u"timbangan"_s}}).draft.units.first().name, u"kg"_s);
        QCOMPARE(shop.one(kinds, {{u"A"_s}, {u"1000"_s}, {u"Takaran"_s}}).draft.units.first().name, u"liter"_s);
        QCOMPARE(shop.one(kinds, {{u"A"_s}, {u"1000"_s}, {u"borongan"_s}}).problem, RowProblem::KindUnknown);
        QCOMPARE(shop.one(kPrice, {{u""_s}, {u"3500"_s}}).problem, RowProblem::NameMissing);
        QCOMPARE(shop.one(kPrice, {{QString(81, u'a')}, {u"3500"_s}}).problem, RowProblem::NameTooLong);
        QCOMPARE(shop.one({u"Nama"_s, u"Harga jual"_s, u"Cara jual"_s, u"Satuan"_s}, {{u"A"_s}, {u"1000"_s}, {u"Timbangan"_s}, {u"ember"_s}}).problem, RowProblem::UnitUnknown);
    }

    void timbangan()
    {
        Importer shop;
        for (const SheetText &stock : {SheetText{u"12,5"_s}, SheetText{u"12.5"_s}, number(u"12.5"_s)}) {
            const auto row = shop.one(kQty, {{u"Beras"_s}, {u"15000"_s}, {u"Timbangan"_s}, stock, {u"13200"_s}});
            QCOMPARE(row.stock, 12'500);
        }
        for (const SheetText &stock : {SheetText{u"1.000"_s}, number(u"1.5"_s), number(u"-2"_s), SheetText{u"banyak"_s}})
            QCOMPARE(shop.one(kQty, {{u"Mi"_s}, {u"3500"_s}, {}, stock, {u"2950"_s}}).problem, RowProblem::QtyWrong);
        QCOMPARE(shop.one(kQty, {{u"Mi"_s}, {u"3500"_s}, {}, number(u"96"_s), {u"2950"_s}}).stock, 96'000);
    }

    void stokAwal_perluModal()
    {
        Importer shop;
        QCOMPARE(shop.one(kQty, {{u"Mi"_s}, {u"3500"_s}, {}, {u"96"_s}, {}}).problem, RowProblem::CostMissing);
        const auto plan = shop.plan(kQty, {{{u"Mi"_s}, {u"3500"_s}, {}, {u"96"_s}, {u"2.950"_s}}, {{u"Teh"_s}, {u"4000"_s}, {}, {}, {u"3200"_s}}});
        const auto saved = shop.service.save(plan, ExistingItems::Skip, shop.owner());
        QVERIFY(saved.ok());
        QCOMPARE(saved.value().added, 2);
        const auto item = shop.catalog->search(u"Mi"_s, {}).value(0);
        QCOMPARE(item.stockQty, 96'000);
        QCOMPARE(item.averageCost, 2950);
        QCOMPARE(shop.number(u"SELECT stock_value FROM items WHERE name = 'Mi'"_s), 283'200);
        const auto moves = shop.stock->history({item.id});
        QCOMPARE(moves.size(), 1);
        QCOMPARE(moves[0].kind, MoveKind::In);
        QCOMPARE(moves[0].note, u"Impor"_s);
        const auto tea = shop.catalog->search(u"Teh"_s, {}).value(0);
        QVERIFY(tea.hasCost);
        QCOMPARE(tea.averageCost, 3200);
        QVERIFY(!tea.hasHistory);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void kemasan()
    {
        Importer shop;
        const auto plan = shop.plan(kPack, {{{u"Mi"_s}, {u"3500"_s}, {u"dus"_s}, {u"40"_s}, {u"128000"_s}, {u"18990000001280"_s}},
                                            {{u"mi"_s}, {}, {u"renteng"_s}, {u"5"_s}, {u"17000"_s}, {}},
                                            {{u"Teh"_s}, {u"4000"_s}, {u"krat"_s}, {}, {u"90000"_s}, {}},
                                            {{u"Kopi"_s}, {u"1500"_s}, {u"renceng"_s}, {u"1"_s}, {u"15000"_s}, {}},
                                            {{u"Gula"_s}, {u"1500"_s}, {}, {u"12"_s}, {}, {}}});
        QCOMPARE(plan.rows.size(), 4);
        QCOMPARE(plan.rows[0].status, Status::New);
        QCOMPARE(plan.rows[0].draft.units.size(), 3);
        QCOMPARE(plan.rows[0].draft.units[1].factor, 40'000);
        QCOMPARE(plan.rows[0].draft.units[1].barcode, u"18990000001280"_s);
        QCOMPARE(plan.rows[0].draft.units[2].price, 17'000);
        QCOMPARE(plan.rows[1].problem, RowProblem::PackIncomplete);
        QCOMPARE(plan.rows[1].line, 4);
        QCOMPARE(plan.rows[2].problem, RowProblem::PackSizeWrong);
        QCOMPARE(plan.rows[3].problem, RowProblem::PackIncomplete);
        QCOMPARE(shop.plan(kPack, {{{u"Mi"_s}, {u"3500"_s}, {u"dus"_s}, {u"40"_s}, {u"128000"_s}, {}}, {{u"Mi"_s}, {}, {u"Dus"_s}, {u"20"_s}, {u"65000"_s}, {}}}).rows[0].problem,
                 RowProblem::PackTwice);
    }

    void kemasanKedua_hargaPcsBeda()
    {
        Importer shop;
        shop.seedMockItems();
        const auto plan = shop.plan(kPack, {{{u"Mi goreng instan"_s}, {u"3700"_s}, {u"dus"_s}, {u"40"_s}, {u"135000"_s}, {}}, {{u"Mi goreng instan"_s}, {u"3500"_s}, {u"renteng"_s}, {u"5"_s}, {u"18000"_s}, {}}});
        QCOMPARE(plan.rows.size(), 1);
        QCOMPARE(plan.rows[0].problem, RowProblem::ValueDiffers);
        QCOMPARE(plan.rows[0].args, (QStringList{u"Harga jual"_s, u"2"_s}));
        QCOMPARE(plan.rows[0].line, 3);
        const QStringList headers = kPack + QStringList{u"Barcode"_s};
        const auto code = shop.plan(headers, {{{u"Kecap"_s}, {u"9000"_s}, {}, {}, {}, {}, {u"111"_s}}, {{u"Kecap"_s}, {u"9000"_s}, {u"dus"_s}, {u"12"_s}, {u"100000"_s}, {}, {u"222"_s}}});
        QCOMPARE(code.rows.size(), 1);
        QCOMPARE(code.rows[0].problem, RowProblem::ValueDiffers);
        QCOMPARE(code.rows[0].args.first(), u"Barcode"_s);
    }

    // baris lanjutan ikut cara jual barangnya, jadi yang ditolak hanya barang itu
    void caraJualBeda_barangLainTetapTersimpan()
    {
        Importer shop;
        const QStringList headers{u"Nama"_s, u"Cara jual"_s, u"Satuan"_s, u"Harga jual"_s, u"Kemasan"_s, u"Isi kemasan"_s, u"Harga kemasan"_s};
        const auto plan = shop.plan(headers, {{{u"Telur bebek"_s}, {u"Hitungan"_s}, {u"butir"_s}, {u"2500"_s}, {u"tray"_s}, {u"30"_s}, {u"70000"_s}},
                                              {{u"Telur bebek"_s}, {u"Timbangan"_s}, {}, {}, {u"setengah kilo"_s}, {u"0,5"_s}, {u"15000"_s}},
                                              {{u"Gula"_s}, {}, {u"kg"_s}, {u"18000"_s}, {}, {}, {}}});
        QCOMPARE(plan.rows.size(), 2);
        QCOMPARE(plan.rows[0].problem, RowProblem::PackSizeWrong);
        QCOMPARE(plan.rows[0].line, 3);
        QCOMPARE(shop.service.save(plan, ExistingItems::Skip, shop.owner()).value().added, 1);
    }

    void gagalDisimpan_barisnyaDisebut()
    {
        Importer shop;
        const auto plan = shop.plan(kPrice, {{{u"Gula"_s}, {u"18000"_s}}, {{u"Kecap"_s}, {u"9000"_s}}});
        QVERIFY(shop.catalog->saveItem({{}, u"Kecap"_s, shop.category(u"Sembako"_s), SellKind::Count, 0, {{0, u"pcs"_s, 1000, true, 9000, {}}}}, shop.owner()).ok());
        const auto failed = shop.service.save(plan, ExistingItems::Skip, shop.owner());
        QCOMPARE(codeOf(failed), ErrorCode::ImportRowFailed);
        QCOMPARE(failed.error().args.value(0), u"3"_s);
        QVERIFY(errorText(failed.error()).contains(u"Kecap"_s));
        QVERIFY(shop.catalog->search(u"Gula"_s, {}).isEmpty());
    }

    void hargaTetap_tidakDihitung()
    {
        Importer shop;
        shop.seedMockItems();
        const QStringList headers{u"Nama"_s, u"Harga jual"_s, u"Kemasan"_s, u"Isi kemasan"_s, u"Harga kemasan"_s};
        const auto plan = shop.plan(headers, {{{u"Mi goreng instan"_s}, {u"3500"_s}, {u"dus"_s}, {u"40"_s}, {u"130000"_s}}, {{u"Teh botol 350 ml"_s}, {u"4000"_s}, {}, {}, {}}, {{u"Beras ramos"_s}, {u"16000"_s}, {}, {}, {}}});
        QCOMPARE(plan.count(Status::Existing), 3);
        QCOMPARE(plan.rows[0].changes().size(), 1);
        QCOMPARE(plan.rows[0].changes()[0].unit.name, u"dus"_s);
        QCOMPARE(plan.rows[0].changes()[0].price, 130'000);
        QVERIFY(plan.rows[1].changes().isEmpty());
        QCOMPARE(shop.service.save(plan, ExistingItems::UpdatePrice, shop.owner()).value().updated, 2);
        QCOMPARE(shop.catalog->item(shop.id("mi"))->units[1].price, 130'000);
        QCOMPARE(shop.catalog->item(shop.id("beras"))->base().price, 16'000);
    }

    // 18 barcode rusak karena CSV-nya disimpan lewat Excel, padahal yang diganti hanya harga
    void barcodeRusak_barangLama()
    {
        Importer shop;
        shop.seedMockItems();
        const auto plan = shop.plan(kCode, {{{u"Mi goreng instan"_s}, {u"3600"_s}, {u"8,99E+12"_s}}, {{u"Beras ramos"_s}, {u"16000"_s}, {u"#N/A"_s}}, {{u"Kecap"_s}, {u"9000"_s}, {u"8,99E+12"_s}},
                                            {{u"Teh botol 350 ml"_s}, {u"4500"_s}, {u"#N/A"_s}}});
        QCOMPARE(plan.rows[3].status, Status::Existing);
        QCOMPARE(plan.rows[0].status, Status::Existing);
        QCOMPARE(plan.rows[1].status, Status::Existing);
        QCOMPARE(plan.rows[2].problem, RowProblem::BarcodeDamaged);
        QVERIFY(shop.service.save(plan, ExistingItems::UpdatePrice, shop.owner()).ok());
        QCOMPARE(shop.catalog->item(shop.id("mi"))->base().barcode, u"8990000001280"_s);
    }

    void kembarDiFile()
    {
        Importer shop;
        const auto plan = shop.plan(kCode, {{{u"Mi"_s}, {u"3500"_s}, {u"8990000001280"_s}},
                                            {{u"MI"_s}, {u"4000"_s}, {}},
                                            {{u"Teh"_s}, {u"4000"_s}, {u"8990000001280"_s}},
                                            {{u"Kopi"_s}, {u"4000"_s}, {u"012345678905"_s}},
                                            {{u"Susu"_s}, {u"4000"_s}, {u"0012345678905"_s}}});
        QCOMPARE(plan.rows[1].problem, RowProblem::NameTwice);
        QCOMPARE(plan.rows[1].args, QStringList{u"2"_s});
        QCOMPARE(plan.rows[2].problem, RowProblem::BarcodeTwice);
        QCOMPARE(plan.rows[2].args, (QStringList{u"8990000001280"_s, u"2"_s}));
        QCOMPARE(plan.rows[4].problem, RowProblem::BarcodeTwice);
        QCOMPARE(plan.count(Status::New), 2);
        QCOMPARE(plan.count(Status::Problem), 3);
    }

    void sudahAda()
    {
        Importer shop;
        shop.seedMockItems();
        const auto before = shop.allStates();
        const QStringList headers{u"Nama"_s, u"Harga jual"_s, u"Barcode"_s, u"Kemasan"_s, u"Isi kemasan"_s, u"Harga kemasan"_s, u"Stok awal"_s, u"Harga modal"_s};
        const auto plan = shop.plan(headers, {{{u"mi goreng INSTAN"_s}, {u"3600"_s}, {}, {u"dus"_s}, {u"40"_s}, {u"130000"_s}, {u"999"_s}, {u"1"_s}},
                                              {{u"Teh botol dingin"_s}, {u"4500"_s}, {u"8990000001350"_s}, {}, {}, {}, {}, {}},
                                              {{u"Barang baru"_s}, {u"1000"_s}, {}, {}, {}, {}, {}, {}}});
        QCOMPARE(plan.rows[0].existingId, std::optional(shop.id("mi")));
        QCOMPARE(plan.rows[1].existingId, std::optional(shop.id("teh")));
        QCOMPARE(plan.count(Status::Existing), 2);

        auto saved = shop.service.save(plan, ExistingItems::Skip, shop.owner());
        QCOMPARE(saved.value().added, 1);
        QCOMPARE(saved.value().updated, 0);
        QCOMPARE(shop.catalog->item(shop.id("mi"))->base().price, 3500);

        const auto again = shop.plan(headers, {{{u"mi goreng INSTAN"_s}, {u"3600"_s}, {}, {u"dus"_s}, {u"40"_s}, {u"130000"_s}, {u"999"_s}, {u"1"_s}}});
        saved = shop.service.save(again, ExistingItems::UpdatePrice, shop.owner());
        QCOMPARE(saved.value().updated, 1);
        const auto item = *shop.catalog->item(shop.id("mi"));
        QCOMPARE(item.name, u"Mi goreng instan"_s);
        QCOMPARE(item.base().price, 3600);
        QCOMPARE(item.base().barcode, u"8990000001280"_s);
        QCOMPARE(item.units[1].price, 130'000);
        QCOMPARE(item.averageCost, 2950);
        for (auto it = before.begin(); it != before.end(); ++it)
            QCOMPARE(shop.allStates().value(it.key()).qty, it.value().qty);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void satuanBeda_ditolak()
    {
        Importer shop;
        shop.seedMockItems();
        const auto row = shop.one({u"Nama"_s, u"Harga jual"_s, u"Cara jual"_s, u"Satuan"_s}, {{u"Beras ramos"_s}, {u"15"_s}, {u"Timbangan"_s}, {u"gram"_s}});
        QCOMPARE(row.problem, RowProblem::UnitDiffers);
        QCOMPARE(row.args, QStringList{u"kg"_s});
    }

    void satuanKosong_bukanBeda()
    {
        Importer shop;
        shop.seedMockItems();
        const QStringList headers{u"Nama"_s, u"Harga jual"_s, u"Satuan"_s};
        QVERIFY(shop.service.save(shop.plan(headers, {{{u"Kecap"_s}, {u"9000"_s}, {u"botol"_s}}}), ExistingItems::Skip, shop.owner()).ok());
        const auto plan = shop.plan(headers, {{{u"Kecap"_s}, {u"9500"_s}, {}}, {{u"Beras ramos"_s}, {u"16000"_s}, {u" "_s}}});
        QCOMPARE(plan.count(Status::Existing), 2);
        QCOMPARE(shop.service.save(plan, ExistingItems::UpdatePrice, shop.owner()).value().updated, 2);
        QCOMPARE(shop.catalog->search(u"Kecap"_s, {}).value(0).base().price, 9500);
        QCOMPARE(shop.catalog->search(u"Kecap"_s, {}).value(0).base().name, u"botol"_s);
        QCOMPARE(shop.catalog->item(shop.id("beras"))->base().price, 16'000);
    }

    // barang lama hanya ganti harga, jadi kolom stoknya tidak dinilai
    void stokBarangLama_diabaikan()
    {
        Importer shop;
        shop.seedMockItems();
        const QStringList headers{u"Nama"_s, u"Harga jual"_s, u"Stok awal"_s, u"Harga modal"_s, u"Ingatkan sisa"_s};
        const auto plan = shop.plan(headers, {{{u"Mi goreng instan"_s}, {u"3600"_s}, {u"96"_s}, {}, {}},
                                              {{u"Beras ramos"_s}, {u"16000"_s}, {u"12,5"_s}, {u"abc"_s}, {u"2,5"_s}},
                                              {{u"Barang baru"_s}, {u"1000"_s}, {u"5"_s}, {}, {}},
                                              {{u"Barang lain"_s}, {u"1000"_s}, {u"1,5"_s}, {u"800"_s}, {}}});
        QCOMPARE(plan.rows[0].status, Status::Existing);
        QCOMPARE(plan.rows[1].status, Status::Existing);
        QCOMPARE(plan.rows[2].problem, RowProblem::CostMissing);
        QCOMPARE(plan.rows[3].problem, RowProblem::QtyWrong);
    }

    void kemasanBeda_ditolak()
    {
        Importer shop;
        shop.seedMockItems();
        const auto size = shop.plan(kPack, {{{u"Mi goreng instan"_s}, {u"3600"_s}, {u"dus"_s}, {u"24"_s}, {u"72000"_s}, {}}}).rows.value(0);
        QCOMPARE(size.problem, RowProblem::PackDiffers);
        QCOMPARE(size.args, (QStringList{u"dus"_s, u"40 pcs"_s}));
        const auto unknown = shop.plan(kPack, {{{u"Mi goreng instan"_s}, {u"3600"_s}, {u"bal"_s}, {u"20"_s}, {u"66000"_s}, {}}}).rows.value(0);
        QCOMPARE(unknown.problem, RowProblem::PackUnknown);
        QCOMPARE(unknown.args, QStringList{u"bal"_s});
        QCOMPARE(shop.plan(kPack, {{{u"Mi goreng instan"_s}, {u"3600"_s}, {u"DUS"_s}, {u"40"_s}, {u"130000"_s}, {}}}).rows.value(0).status, Status::Existing);
    }

    void rumusGagal_ditandai()
    {
        Importer shop;
        shop.seedMockItems();
        const auto code = shop.one(kCode, {{u"Mi"_s}, {u"3500"_s}, {u"#N/A"_s}});
        QCOMPARE(code.problem, RowProblem::FormulaFailed);
        QCOMPARE(code.args, (QStringList{u"Barcode"_s, u"#N/A"_s}));
        QCOMPARE(shop.one(kCode, {{u"#REF!"_s}, {u"3500"_s}, {}}).problem, RowProblem::FormulaFailed);
        QCOMPARE(shop.one(kCode, {{u"Mi"_s}, {u"#DIV/0!"_s}, {}}).problem, RowProblem::FormulaFailed);
        QCOMPARE(shop.one(kCode, {{u"Mi"_s}, {u"#ERROR!"_s}, {}}).problem, RowProblem::FormulaFailed);
        QCOMPARE(shop.one(kCode, {{u"Lem #1"_s}, {u"3500"_s}, {}}).status, Status::New);
        QCOMPARE(shop.one(kCode, {{u"#HEMAT!"_s}, {u"3500"_s}, {}}).status, Status::New);
        QCOMPARE(shop.one({u"Nama"_s, u"Harga jual"_s, u"Stok awal"_s}, {{u"Mi goreng instan"_s}, {u"3600"_s}, {u"#N/A"_s}}).status, Status::Existing);
        QCOMPARE(shop.one({u"Nama"_s, u"Harga jual"_s, u"Catatan"_s}, {{u"Mi"_s}, {u"3500"_s}, {u"#N/A"_s}}).status, Status::New);

        const auto sheet = sheetXml("<row r=\"1\"><c r=\"A1\" t=\"str\"><v>Nama</v></c><c r=\"B1\" t=\"str\"><v>Harga jual</v></c><c r=\"C1\" t=\"str\"><v>Barcode</v></c></row>"
                                    "<row r=\"2\"><c r=\"A2\" t=\"str\"><v>Mi</v></c><c r=\"B2\"><v>3500</v></c><c r=\"C2\" t=\"e\"><f>VLOOKUP(1,A1,1)</f><v>#N/A</v></c></row>");
        const auto rows = readSheet(workbook("<sheet r:id=\"rId1\"/>", {{u"xl/worksheets/sheet1.xml"_s, sheet}}), u"a.xlsx"_s);
        QCOMPARE(shop.service.plan(rows.value()).value().rows.value(0).problem, RowProblem::FormulaFailed);
    }

    void modalLama_hilangKalauSatuannyaDiganti()
    {
        Importer shop;
        const auto plan = shop.plan({u"Nama"_s, u"Harga jual"_s, u"Cara jual"_s, u"Harga modal"_s}, {{{u"Telur"_s}, {u"30000"_s}, {u"Timbangan"_s}, {u"28000"_s}}});
        QVERIFY(shop.service.save(plan, ExistingItems::Skip, shop.owner()).ok());
        auto item = shop.catalog->search(u"Telur"_s, {}).value(0);
        QCOMPARE(item.averageCost, 28'000);
        ItemDraft draft{item.id, item.name, item.categoryId, item.kind, item.lowQty, item.units};
        draft.units.first().price = 31'000;
        QVERIFY(shop.catalog->saveItem(draft, shop.owner()).ok());
        QCOMPARE(shop.catalog->item(item.id)->averageCost, 28'000);

        draft.units.first().name = u"gram"_s;
        draft.units.first().price = 31;
        QVERIFY(shop.catalog->saveItem(draft, shop.owner()).ok());
        item = *shop.catalog->item(item.id);
        QVERIFY(!item.hasCost);
        QCOMPARE(item.averageCost, 0);
        QCOMPARE(codeOf(shop.stock->correctTo(item.id, 1'000'000, CorrectionReason::Miscount, {}, {}, shop.owner())), ErrorCode::CostRequired);
    }

    void barcodeMilikBarangLain()
    {
        Importer shop;
        shop.seedMockItems();
        const auto row = shop.one(kCode, {{u"Teh botol 350 ml"_s}, {u"4000"_s}, {u"8990000001280"_s}});
        QCOMPARE(row.problem, RowProblem::BarcodeTaken);
        QCOMPARE(row.args, QStringList{u"Mi goreng instan"_s});
    }

    void kategoriBaru_dibuat()
    {
        Importer shop;
        const QStringList headers{u"Nama"_s, u"Harga jual"_s, u"Kategori"_s};
        const auto plan = shop.plan(headers, {{{u"A"_s}, {u"1000"_s}, {u"Obat"_s}}, {{u"B"_s}, {u"1000"_s}, {u"obat"_s}}, {{u"C"_s}, {u"1000"_s}, {u"sembako"_s}}});
        const auto before = shop.catalog->categories().size();
        QVERIFY(shop.service.save(plan, ExistingItems::Skip, shop.owner()).ok());
        QCOMPARE(shop.catalog->categories().size(), before + 1);
        QCOMPARE(shop.catalog->search(u"C"_s, {}).value(0).categoryId, shop.category(u"Sembako"_s));
    }

    void semuaAtauTidak()
    {
        Importer shop;
        const QStringList headers = kQty + QStringList{u"Kategori"_s};
        const auto plan = shop.plan(headers, {{{u"A"_s}, {u"100"_s}, {}, {u"5"_s}, {u"80"_s}, {u"Obat"_s}}, {{u"B"_s}, {u"100"_s}, {}, {u"5"_s}, {u"80"_s}, {u"Obat"_s}}});
        QVERIFY(shop.exec(u"CREATE TRIGGER uji BEFORE INSERT ON stock_moves WHEN (SELECT count(*) FROM stock_moves) = 1 BEGIN SELECT RAISE(ABORT, 'uji'); END"_s));
        const auto categories = shop.catalog->categories().size();
        QVERIFY(!shop.service.save(plan, ExistingItems::Skip, shop.owner()).ok());
        QCOMPARE(shop.number(u"SELECT count(*) FROM items"_s), 0);
        QCOMPARE(shop.number(u"SELECT count(*) FROM stock_moves"_s), 0);
        QCOMPARE(shop.catalog->categories().size(), categories);
        QVERIFY(shop.exec(u"DROP TRIGGER uji"_s));
        QCOMPARE(shop.service.save(plan, ExistingItems::Skip, shop.owner()).value().added, 2);
    }

    void perluPemilik()
    {
        Importer shop;
        const auto plan = shop.plan(kPrice, {{{u"A"_s}, {u"1000"_s}}});
        QCOMPARE(codeOf(shop.service.save(plan, ExistingItems::Skip, shop.cashier())), ErrorCode::NeedsOwner);
        QCOMPARE(shop.number(u"SELECT count(*) FROM items"_s), 0);
    }

    void bolakBalik_data()
    {
        QTest::addColumn<QString>("name");
        QTest::newRow("xlsx") << u"barang.xlsx"_s;
        QTest::newRow("csv titik koma") << u"barang.csv"_s;
        QTest::newRow("csv koma") << u"barang2.csv"_s;
    }

    void bolakBalik()
    {
        QFETCH(QString, name);
        Shop original;
        original.seedMockItems();
        const auto table = itemTable(*original.catalog);
        const auto content = name.endsWith(u"xlsx"_s) ? toXlsx({table}).value() : toCsv(table, name == u"barang.csv"_s ? CsvStyle{} : CsvStyle{u',', u'.'});
        Importer copy;
        const auto rows = readSheet(content, name);
        QVERIFY2(rows.ok(), rows.ok() ? "" : qPrintable(errorText(rows.error())));
        const auto plan = copy.service.plan(rows.value()).value();
        QCOMPARE(plan.count(Status::New), 24);
        QCOMPARE(plan.rows.size(), 24);
        QVERIFY(copy.service.save(plan, ExistingItems::Skip, copy.owner()).ok());
        const auto a = original.catalog->list(ItemFilter::All, {}), b = copy.catalog->list(ItemFilter::All, {});
        QCOMPARE(b.size(), a.size());
        for (int i = 0; i < a.size(); ++i) {
            QCOMPARE(b[i].name, a[i].name);
            QCOMPARE(b[i].kind, a[i].kind);
            QCOMPARE(b[i].stockQty, a[i].stockQty);
            QCOMPARE(b[i].averageCost, a[i].averageCost);
            QCOMPARE(b[i].lowQty, a[i].lowQty);
            QCOMPARE(b[i].units.size(), a[i].units.size());
            for (int u = 0; u < a[i].units.size(); ++u) {
                QCOMPARE(b[i].units[u].name, a[i].units[u].name);
                QCOMPARE(b[i].units[u].factor, a[i].units[u].factor);
                QCOMPARE(b[i].units[u].price, a[i].units[u].price);
                QCOMPARE(b[i].units[u].barcode, a[i].units[u].barcode);
            }
        }
        QCOMPARE(copy.verifyAll(), QString());
    }

    void judulKolomInggris_dikenali()
    {
        QTranslator english;
        QVERIFY(english.load(QCoreApplication::applicationDirPath() + u"/../src/app/kasirstok_en.qm"_s));
        QCoreApplication::installTranslator(&english);
        const auto headers = itemHeaders();
        QCoreApplication::removeTranslator(&english);
        QVERIFY(headers != itemHeaders());
        Importer shop;
        const auto row = shop.one(headers, {{u"Rice"_s}, {u"Food"_s}, {u"By weight"_s}, {u"kg"_s}, {u"13200"_s}, {u"15000"_s}, {u"5"_s}, {}, {u"2"_s}, {u"sack"_s}, {u"25"_s}, {u"360000"_s}, {}});
        QCOMPARE(row.status, Status::New);
        QCOMPARE(row.stock, 5000);
        QCOMPARE(row.unitCost, 13'200);
        QCOMPARE(row.draft.lowQty, 2000);
        QCOMPARE(row.draft.units.value(1).factor, 25'000);
    }

    void fileCsv_data()
    {
        QTest::addColumn<QByteArray>("content");
        const QByteArray lines = "Nama;Harga jual\r\nMi;3500\r\n";
        QTest::newRow("utf8") << lines;
        QTest::newRow("bom") << QByteArray("\xEF\xBB\xBF") + lines;
        QTest::newRow("koma") << QByteArray(lines).replace(';', ',');
        QTest::newRow("tab") << QByteArray(lines).replace(';', '\t');
        QTest::newRow("sep") << QByteArray("sep=;\r\n") + lines;
        QTest::newRow("lf") << QByteArray(lines).replace("\r\n", "\n");
        QTest::newRow("tanpa baris akhir") << lines.trimmed();
        QTest::newRow("kutip") << QByteArray("\"Nama\";\"Harga jual\"\r\n\"Mi\";\"3500\"\r\n");
        const auto wide = QString::fromUtf8(lines);
        QTest::newRow("utf16") << QByteArray("\xFF\xFE") + QByteArray(reinterpret_cast<const char *>(wide.utf16()), wide.size() * 2);
    }

    void fileCsv()
    {
        QFETCH(QByteArray, content);
        const auto rows = readSheet(content, u"barang.csv"_s);
        QVERIFY(rows.ok());
        QCOMPARE(rows.value().size(), 2);
        QCOMPARE(texts(rows.value()[0]), (QStringList{u"Nama"_s, u"Harga jual"_s}));
        QCOMPARE(texts(rows.value()[1]), (QStringList{u"Mi"_s, u"3500"_s}));
        QCOMPARE(rows.value()[1].line, 2);
    }

    void fileCsv_isinya()
    {
        const auto rows = readSheet("Nama;Harga jual;Catatan\r\n\"Mi \"\"pedas\"\"\";3500;\"dua\r\nbaris\"\r\n;;\r\n'=Teh;4000;a\r\nCaf\xE9;5000;b\r\n", u"a.csv"_s).value();
        QCOMPARE(rows.size(), 4);
        QCOMPARE(rows[1].cells[0].text, u"Mi \"pedas\""_s);
        QCOMPARE(rows[1].cells[2].text, u"dua\nbaris"_s);
        QCOMPARE(rows[2].line, 4);
        QCOMPARE(rows[2].cells[0].text, u"=Teh"_s);
        QCOMPARE(rows[3].cells[0].text, u"Café"_s);
    }

    void fileXlsx()
    {
        const QByteArray shared = "<sst><si><t>Nama</t></si><si><r><t>Harga</t></r><r><t xml:space=\"preserve\"> jual</t></r><rPh><t>x</t></rPh></si><si><t>Mi</t></si></sst>";
        const auto sheet = sheetXml("<row r=\"1\"><c r=\"A1\" t=\"s\"><v>0</v></c><c r=\"C1\" t=\"s\"><v>1</v></c></row><row r=\"2\"/>"
                                    "<row r=\"5\"><c r=\"A5\" t=\"s\"><v>2</v></c><c r=\"C5\"><f>A1*2</f><v>3500</v></c></row>"
                                    "<row r=\"6\"><c t=\"inlineStr\"><is><t>Teh</t></is></c><c/><c t=\"str\"><f>x</f><v>4000</v></c></row>");
        const auto file = workbook("<sheet name=\"Sembunyi\" sheetId=\"1\" state=\"hidden\" r:id=\"rId1\"/><sheet name=\"Barang\" sheetId=\"2\" r:id=\"rId2\"/>",
                                   {{u"xl/sharedStrings.xml"_s, shared}, {u"xl/worksheets/sheet1.xml"_s, sheetXml("")}, {u"xl/worksheets/sheet2.xml"_s, sheet}});
        const auto rows = readSheet(file, u"barang.xlsx"_s);
        QVERIFY(rows.ok());
        QCOMPARE(rows.value().size(), 3);
        QCOMPARE(texts(rows.value()[0]), (QStringList{u"Nama"_s, QString(), u"Harga jual"_s}));
        QCOMPARE(rows.value()[1].line, 5);
        QCOMPARE(rows.value()[1].cells[2].text, u"3500"_s);
        QVERIFY(rows.value()[1].cells[2].number && !rows.value()[1].cells[0].number);
        QCOMPARE(rows.value()[2].cells[0].text, u"Teh"_s);
        QVERIFY(!rows.value()[2].cells[2].number);
    }

    // yang dibaca lembar yang terbuka waktu disimpan
    void beberapaLembar()
    {
        const auto row = [](const QByteArray &name) { return sheetXml("<row><c t=\"str\"><v>" + name + "</v></c></row>"); };
        const QList<ZipEntry> sheets{{u"xl/worksheets/sheet1.xml"_s, row("satu")}, {u"xl/worksheets/sheet2.xml"_s, row("dua")}};
        const QByteArray first = "<sheet name=\"Januari\" sheetId=\"1\" r:id=\"rId1\"/>", second = "<sheet name=\"Desember\" sheetId=\"2\" r:id=\"rId2\"/>",
                         hidden = "<sheet name=\"Rahasia\" sheetId=\"2\" state=\"hidden\" r:id=\"rId2\"/>";
        const auto read = [&](const QByteArray &list, const QByteArray &tab) {
            SheetInfo info;
            const auto rows = readSheet(workbook(list, sheets, tab), u"a.xlsx"_s, &info);
            return u"%1 %2 %3"_s.arg(rows.value()[0].cells[0].text, info.name).arg(info.others);
        };
        QCOMPARE(read(first + second, {}), u"satu Januari 1"_s);
        QCOMPARE(read(first + second, "1"), u"dua Desember 1"_s);
        QCOMPARE(read(first + second, "7"), u"satu Januari 1"_s);
        QCOMPARE(read(first + hidden, "1"), u"satu Januari 0"_s);
    }

    // 1/2 diketik di Excel jadi tanggal
    void selTanggal()
    {
        const QByteArray styles = "<styleSheet><numFmts><numFmt numFmtId=\"164\" formatCode=\"dd/mm/yyyy\"/><numFmt numFmtId=\"165\" formatCode=\"&quot;Rp&quot;#,##0_-;[Red]-#,##0\"/>"
                                  "<numFmt numFmtId=\"166\" formatCode=\"General\"/></numFmts><cellStyleXfs><xf numFmtId=\"14\"/></cellStyleXfs>"
                                  "<cellXfs><xf numFmtId=\"0\"/><xf numFmtId=\"16\"/><xf numFmtId=\"164\"/><xf numFmtId=\"165\"/><xf numFmtId=\"166\"/><xf numFmtId=\"4\"/></cellXfs></styleSheet>";
        Importer shop;
        for (int style = 0; style < 6; ++style) {
            const auto sheet = sheetXml("<row r=\"1\"><c t=\"str\"><v>Nama</v></c><c t=\"str\"><v>Harga jual</v></c><c t=\"str\"><v>Satuan</v></c><c t=\"str\"><v>Stok awal</v></c><c t=\"str\"><v>Harga modal</v></c></row>"
                                        "<row r=\"2\"><c t=\"str\"><v>Bawang</v></c><c><v>42000</v></c><c t=\"str\"><v>kg</v></c><c s=\"" + QByteArray::number(style) + "\"><v>46054</v></c><c><v>38000</v></c></row>");
            const auto rows = readSheet(workbook("<sheet r:id=\"rId1\"/>", {{u"xl/worksheets/sheet1.xml"_s, sheet}, {u"xl/styles.xml"_s, styles}}), u"a.xlsx"_s);
            const auto row = shop.service.plan(rows.value()).value().rows.value(0);
            const bool date = style == 1 || style == 2;
            QCOMPARE(row.status, date ? Status::Problem : Status::New);
            if (date) {
                QCOMPARE(row.problem, RowProblem::DateInstead);
                QCOMPARE(row.args, QStringList{u"Stok awal"_s});
            }
        }
    }

    void ekorKolomKosong()
    {
        Importer shop;
        const QByteArray tail(300, ';');
        const auto rows = readSheet("Nama;Harga jual" + tail + "\nKecap;9000" + tail + "\n", u"a.csv"_s);
        QCOMPARE(shop.service.plan(rows.value()).value().count(Status::New), 1);
    }

    void fileDitolak()
    {
        const auto code = [](const QByteArray &content, const QString &name = u"a.xlsx"_s) { return codeOf(readSheet(content, name)); };
        QCOMPARE(code("\xD0\xCF\x11\xE0\xA1\xB1\x1A\xE1"_ba + QByteArray(600, 'x'), u"a.xls"_s), ErrorCode::ImportOldExcel);
        QCOMPARE(code("\x89PNG\r\n\x1a\n\0\0\0\rIHDR"_ba), ErrorCode::ImportUnreadable);
        QCOMPARE(code(writeZip({{u"word/document.xml"_s, "<a/>"}}).value()), ErrorCode::ImportUnreadable);
        QCOMPARE(code("PK\x03\x04rusak"_ba), ErrorCode::ImportUnreadable);
        QCOMPARE(code({}), ErrorCode::ImportEmpty);
        QCOMPARE(code("\r\n\r\n", u"a.csv"_s), ErrorCode::ImportEmpty);
        QCOMPARE(code(workbook("<sheet r:id=\"rId1\"/>", {{u"xl/worksheets/sheet1.xml"_s, "<worksheet><sheetData><row>"}})), ErrorCode::ImportUnreadable);
        QByteArray many = "Nama;Harga jual\n";
        for (int i = 0; i < 10'000; ++i)
            many += "Barang " + QByteArray::number(i) + ";100\n";
        QCOMPARE(readSheet(many, u"a.csv"_s).value().size(), 10'001);
        QCOMPARE(code(many + "Satu lagi;100\n", u"a.csv"_s), ErrorCode::ImportTooLarge);

        Importer shop;
        const auto plan = [&](const QByteArray &csv) { return shop.service.plan(readSheet(csv, u"a.csv"_s).value()); };
        QCOMPARE(codeOf(plan("Nama;Barcode\nMi;1\n")), ErrorCode::ImportColumns);
        QCOMPARE(plan("Nama;Barcode\nMi;1\n").error().args, QStringList{u"Harga jual"_s});
        QCOMPARE(plan("apa;saja\n1;2\n").error().args, QStringList{u"Nama, Harga jual"_s});
        QCOMPARE(codeOf(plan("Nama;Harga jual\n")), ErrorCode::ImportEmpty);
    }

    void sepuluhRibuBaris()
    {
        SheetTable table{u"Barang"_s, itemHeaders(), {}};
        for (int i = 0; i < 10'000; ++i)
            table.rows << QList<Cell>{Cell::of(u"Barang nomor %1"_s.arg(i)), Cell::of(u"Kategori %1"_s.arg(i % 6)), Cell::of(u"Hitungan"_s), Cell::of(u"pcs"_s), Cell::money(1000 + i),
                                      Cell::money(1500 + i), Cell::quantity(24'000), Cell::of(QString::number(8'990'000'000'000 + i)), Cell::quantity(5000)};
        const auto content = toXlsx({table}).value();
        Importer shop;
        QElapsedTimer timer;
        timer.start();
        const auto rows = readSheet(content, u"a.xlsx"_s).value();
        const auto plan = shop.service.plan(rows).value();
        const auto read = timer.restart();
        QCOMPARE(plan.count(Status::New), 10'000);
        QCOMPARE(shop.service.save(plan, ExistingItems::Skip, shop.owner()).value().added, 10'000);
        const auto saved = timer.restart();
        const auto again = shop.service.plan(rows).value();
        qInfo() << "baca dan periksa" << read << "ms, simpan" << saved << "ms, periksa lagi" << timer.elapsed() << "ms";
        QCOMPARE(again.count(Status::Existing), 10'000);
        QVERIFY(read < 3000);
        QVERIFY(saved < 10'000);
    }
};

QTEST_GUILESS_MAIN(TstImport)
#include "tst_import.moc"
