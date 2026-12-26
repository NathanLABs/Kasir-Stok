#include "core/exportfile.h"
#include "core/reporttables.h"
#include "core/zipfile.h"
#include "support.h"

#include <QElapsedTimer>
#include <QRegularExpression>
#include <QTest>
#include <QXmlStreamReader>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

const DateRange kDay{{2026, 12, 23}, {2026, 12, 23}};

struct XmlCell
{
    QString place;
    QString type;
    QString style;
    QString text;
    QHash<QString, QString> attributes;
};

QList<XmlCell> cellsOf(const QByteArray &xml, const QString &element)
{
    QList<XmlCell> cells;
    QXmlStreamReader reader(xml);
    while (!reader.atEnd()) {
        if (reader.readNext() != QXmlStreamReader::StartElement || reader.name() != element)
            continue;
        XmlCell cell;
        for (const auto &attribute : reader.attributes())
            cell.attributes.insert(attribute.name().toString(), attribute.value().toString());
        cell.place = cell.attributes.value(u"r"_s);
        cell.type = cell.attributes.value(u"t"_s) + cell.attributes.value(u"value-type"_s);
        cell.style = cell.attributes.value(u"s"_s);
        cell.text = reader.readElementText(QXmlStreamReader::IncludeChildElements);
        cells << cell;
    }
    if (reader.hasError())
        qFatal("XML rusak: %s", qPrintable(reader.errorString()));
    return cells;
}

XmlCell at(const QList<XmlCell> &cells, const QString &place)
{
    for (const auto &cell : cells) {
        if (cell.place == place)
            return cell;
    }
    return {};
}

SheetTable mixed()
{
    return {u"Uji"_s,
            {u"Nama"_s, u"Barcode"_s, u"Uang"_s, u"Banyaknya"_s, u"Tanggal"_s, u"Jam"_s},
            {{Cell::of(u"Telur & <ayam>"_s), Cell::of(u"8990000001280"_s), Cell::money(-5000), Cell::quantity(12'500), Cell::day({2026, 12, 23}), Cell::time({14, 7})},
             {Cell::of(u"=1+1"_s), Cell(), Cell::money(1'250'000), Cell::quantity(3000), Cell::day({2026, 1, 2}), Cell::time({0, 0})}}};
}

} // namespace

class TstExport : public QObject
{
    Q_OBJECT
private slots:
    void csv_persis()
    {
        const SheetTable t{u"Uji"_s,
                           {u"Nama"_s, u"Uang"_s, u"Banyaknya"_s, u"Tanggal"_s, u"Jam"_s},
                           {{Cell::of(u"Telur; besar \"A\""_s), Cell::money(-5000), Cell::quantity(12'500), Cell::day({2026, 12, 23}), Cell::time({14, 7})}}};
        QCOMPARE(toCsv(t, {}), QByteArray("\xEF\xBB\xBFNama;Uang;Banyaknya;Tanggal;Jam\r\n\"Telur; besar \"\"A\"\"\";-5000;12,5;2026-12-23;14:07\r\n"));
        QCOMPARE(toCsv(t, {u',', u'.'}), QByteArray("\xEF\xBB\xBFNama,Uang,Banyaknya,Tanggal,Jam\r\n\"Telur; besar \"\"A\"\"\",-5000,12.5,2026-12-23,14:07\r\n"));
        QVERIFY(toCsv(t, {u',', u','}).contains(",\"12,5\","));
    }

    void teksRumus_diamankan()
    {
        SheetTable t{u"Uji"_s, {u"Nama"_s}, {}};
        for (const auto &text : {u"=1+1"_s, u"+62812"_s, u"-5"_s, u"@a"_s, u"\tb"_s, u"biasa"_s})
            t.rows << QList<Cell>{Cell::of(text)};
        const auto csv = toCsv(t, {});
        QVERIFY(csv.contains("\r\n'=1+1\r\n'+62812\r\n'-5\r\n'@a\r\n'\tb\r\nbiasa\r\n"));
        const ZipReader xlsx(toXlsx({t}).value());
        const auto cells = cellsOf(*xlsx.read(u"xl/worksheets/sheet1.xml"_s), u"c"_s);
        QCOMPARE(at(cells, u"A2"_s).text, u"=1+1"_s);
        QCOMPARE(at(cells, u"A2"_s).type, u"inlineStr"_s);
        const ZipReader ods(toOds({t}).value());
        const auto content = *ods.read(u"content.xml"_s);
        QVERIFY(content.contains("<text:p>=1+1</text:p>") && !content.contains("table:formula"));
    }

    void xlsx_dibacaLagi()
    {
        const ZipReader zip(toXlsx({mixed(), mixed()}).value());
        QVERIFY(zip.ok());
        const auto book = *zip.read(u"xl/workbook.xml"_s);
        QCOMPARE(cellsOf(book, u"sheet"_s).size(), 2);
        const auto sheet = *zip.read(u"xl/worksheets/sheet1.xml"_s);
        const auto cells = cellsOf(sheet, u"c"_s);
        QCOMPARE(at(cells, u"A1"_s).text, u"Nama"_s);
        QCOMPARE(at(cells, u"A2"_s).text, u"Telur & <ayam>"_s);
        QCOMPARE(at(cells, u"B2"_s).text, u"8990000001280"_s);
        QCOMPARE(at(cells, u"B2"_s).type, u"inlineStr"_s);
        QCOMPARE(at(cells, u"C2"_s).text, u"-5000"_s);
        QCOMPARE(at(cells, u"C2"_s).type, QString());
        QCOMPARE(at(cells, u"D2"_s).text, u"12.5"_s);
        QCOMPARE(at(cells, u"E2"_s).text, u"46379"_s);
        QCOMPARE(at(cells, u"F2"_s).text.toDouble(), 50820.0 / 86400.0);
        QCOMPARE(at(cells, u"F3"_s).text.toDouble(), 0.0);
        QVERIFY(at(cells, u"B3"_s).place.isEmpty());
        QVERIFY(sheet.contains("state=\"frozen\""));
        for (const auto &name : {u"[Content_Types].xml"_s, u"_rels/.rels"_s, u"xl/_rels/workbook.xml.rels"_s, u"xl/styles.xml"_s}) {
            QXmlStreamReader reader(*zip.read(name));
            while (!reader.atEnd())
                reader.readNext();
            QVERIFY2(!reader.hasError(), qPrintable(name));
        }
    }

    void kolomLewatZ()
    {
        SheetTable wide{u"Lebar"_s, {}, {{}}};
        for (int i = 0; i < 60; ++i) {
            wide.headers << QString::number(i);
            wide.rows[0] << Cell::count(i);
        }
        const ZipReader zip(toXlsx({wide}).value());
        const auto cells = cellsOf(*zip.read(u"xl/worksheets/sheet1.xml"_s), u"c"_s);
        QCOMPARE(at(cells, u"Z2"_s).text, u"25"_s);
        QCOMPARE(at(cells, u"AA2"_s).text, u"26"_s);
        QCOMPARE(at(cells, u"BH2"_s).text, u"59"_s);
    }

    void ods_dibacaLagi()
    {
        const auto ods = toOds({mixed()}).value();
        QCOMPARE(ods.mid(30, 8), QByteArray("mimetype"));
        QCOMPARE(ods.mid(38, 46), QByteArray("application/vnd.oasis.opendocument.spreadsheet"));
        const ZipReader zip(ods);
        const auto cells = cellsOf(*zip.read(u"content.xml"_s), u"table-cell"_s);
        QCOMPARE(cells[6].text, u"Telur & <ayam>"_s);
        QCOMPARE(cells[7].type, u"string"_s);
        QCOMPARE(cells[8].type, u"float"_s);
        QCOMPARE(cells[8].attributes.value(u"value"_s), u"-5000"_s);
        QCOMPARE(cells[9].attributes.value(u"value"_s), u"12.5"_s);
        QCOMPARE(cells[10].attributes.value(u"date-value"_s), u"2026-12-23"_s);
        QCOMPARE(cells[11].attributes.value(u"time-value"_s), u"PT14H07M00S"_s);
        QVERIFY(zip.read(u"META-INF/manifest.xml"_s)->contains("content.xml"));
    }

    void html_diamankan()
    {
        const SheetTable t{u"Uji"_s, {u"Nama"_s, u"Uang"_s, u"Jam"_s}, {{Cell::of(u"<b>&"_s), Cell::money(1'250'000), Cell::time({14, 7})}}};
        const auto html = toHtml(u"Laporan <1>"_s, {t}, u"id"_s);
        QVERIFY(html.contains("<html lang=\"id\">"));
        QVERIFY(html.contains("&lt;b&gt;&amp;") && !html.contains("<b>&"));
        QVERIFY(html.contains("<td class=\"n\">1.250.000</td>"));
        QVERIFY(html.contains("14.07"));
        QVERIFY(html.contains("Laporan &lt;1&gt;"));
        QVERIFY(toHtml(u"R"_s, {t}, u"en"_s).contains("14:07"));
    }

    void namaLembar()
    {
        const QString longName(40, u'a');
        const auto name = [](const QString &text) { return SheetTable{text, {u"A"_s}, {}}; };
        const ZipReader zip(toXlsx({name(u"Omzet: per/hari?"_s), name(longName), name(longName), name(u"[]"_s), name(u"omzet perhari"_s)}).value());
        QStringList names;
        for (const auto &sheet : cellsOf(*zip.read(u"xl/workbook.xml"_s), u"sheet"_s))
            names << sheet.attributes.value(u"name"_s);
        QCOMPARE(names[0], u"Omzet perhari"_s);
        QCOMPARE(names[1], QString(31, u'a'));
        QCOMPARE(names[2], QString(27, u'a') + u" (2)"_s);
        QCOMPARE(names[3], u"1"_s);
        QCOMPARE(names[4], u"omzet perhari (2)"_s);
    }

    void hurufKontrol_dibuang()
    {
        const SheetTable t{u"Uji"_s, {u"Nama"_s}, {{Cell::of(u"Mi"_s + QChar(1) + u"goreng"_s + QChar(0xffff))}}};
        const ZipReader xlsx(toXlsx({t}).value());
        QCOMPARE(at(cellsOf(*xlsx.read(u"xl/worksheets/sheet1.xml"_s), u"c"_s), u"A2"_s).text, u"Migoreng"_s);
        const ZipReader ods(toOds({t}).value());
        QCOMPARE(cellsOf(*ods.read(u"content.xml"_s), u"table-cell"_s)[1].text, u"Migoreng"_s);
    }

    void zip_rusakDanTerlaluBesar()
    {
        const auto whole = writeZip({{u"a.txt"_s, QByteArray(5'000'000, 'a')}, {u"b.txt"_s, "isi"}}).value();
        const ZipReader good(whole);
        QCOMPARE(good.read(u"b.txt"_s), std::optional(QByteArray("isi")));
        QCOMPARE(good.read(u"a.txt"_s)->size(), 5'000'000);
        QVERIFY(!good.read(u"a.txt"_s, 1'000'000));
        QVERIFY(!good.read(u"tidak-ada.txt"_s));
        QVERIFY(!ZipReader(whole.left(whole.size() / 2)).ok());
        QVERIFY(!ZipReader("bukan zip").ok());
        QVERIFY(!ZipReader({}).ok());
        auto damaged = whole;
        for (int i = 60; i < 200; ++i)
            damaged[i] = char(~damaged[i]);
        QVERIFY(!ZipReader(damaged).read(u"a.txt"_s));
    }

    void laporan_limaTabel()
    {
        Shop shop;
        shop.seedMockItems();
        shop.sampleDay();
        const auto tables = reportTables(*shop.reports, kDay, {u"Toko Berkah"_s});
        QStringList names;
        for (const auto &table : tables) {
            names << table.name;
            for (const auto &row : table.rows)
                QCOMPARE(row.size(), table.headers.size());
        }
        QCOMPARE(names, (QStringList{u"Ringkasan"_s, u"Omzet per hari"_s, u"Cara bayar"_s, u"Barang terjual"_s, u"Daftar transaksi"_s}));
        QCOMPARE(tables[0].rows[0][1].text, u"Toko Berkah"_s);
        QCOMPARE(tables[0].rows[3][1].number, 562'000);
        QCOMPARE(tables[0].rows[4][1].number, 61'950);
        QCOMPARE(tables[1].rows.size(), 1);
        QCOMPARE(tables[2].rows[3][1].number, 60'000);
        QCOMPARE(tables[3].rows.size(), 9);
        Rupiah revenue = 0, sold = 0;
        for (const auto &row : tables[4].rows)
            revenue += row[9].number;
        for (const auto &row : tables[3].rows)
            sold += row[3].number;
        QCOMPARE(revenue, 562'000);
        QCOMPARE(sold, 562'000);
        QCOMPARE(tables[4].rows.size(), 7);
        QCOMPARE(tables[4].rows[2][3].text, u"Batal"_s);
        QCOMPARE(tables[4].rows.last()[2].text, u"0005"_s);
        QCOMPARE(tables[4].rows[5].last().number, 60'000);
        QCOMPARE(tables[4].rows[0].last().kind, Cell::Kind::Empty);
        QCOMPARE(reportTables(*shop.reports, {{2026, 10, 1}, {2026, 12, 31}}, {})[1].rows[2][0].text, u"2026-12"_s);
    }

    void returHariLain_adaTanggalStruknya()
    {
        Shop shop;
        const auto day = shop.sampleDay(SampleDay::WithoutReturn);
        shop.clock.t = at("2026-12-24T10:00:00");
        shop.returnFrom(day.dus, "mi", 5000);
        shop.returnFrom(day.credit, "minyak", 1000);
        const auto rows = reportTables(*shop.reports, {{2026, 12, 24}, {2026, 12, 24}}, {})[4].rows;
        QCOMPARE(rows.size(), 2);
        QCOMPARE(rows[0][2].text, u"0005 (23/12/2026)"_s);
        QCOMPARE(rows[1][9].number, -22'000);
        QCOMPARE(rows[1].last().number, -22'000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void daftarBarang()
    {
        Shop shop;
        shop.seedMockItems();
        const auto draft = *shop.catalog->item(shop.id("mi"));
        ItemDraft more{draft.id, draft.name, draft.categoryId, draft.kind, draft.lowQty, draft.units};
        more.units << ItemUnit{0, u"renteng"_s, 5000, false, 16'500, u"8990000009991"_s};
        QVERIFY(shop.catalog->saveItem(more, shop.owner()).ok());
        const auto table = itemTable(*shop.catalog);
        QCOMPARE(table.headers.size(), 13);
        QCOMPARE(table.rows.size(), 25);
        QList<QList<Cell>> noodles;
        for (const auto &row : table.rows) {
            if (row[0].text == draft.name)
                noodles << row;
        }
        QCOMPARE(noodles.size(), 2);
        QCOMPARE(noodles[0][2].text, u"Hitungan"_s);
        QCOMPARE(noodles[0][4].number, draft.averageCost);
        QCOMPARE(noodles[0][6].number, draft.stockQty);
        QCOMPARE(noodles[0][8].number, draft.lowQty);
        QCOMPARE(noodles[0][9].text, u"renteng"_s);
        QCOMPARE(noodles[0][12].text, u"8990000009991"_s);
        QCOMPARE(noodles[1][9].text, u"dus"_s);
        QCOMPARE(noodles[1][10].number, 40'000);
    }

    void tokoBesar_setahun()
    {
        Shop shop;
        fillBigShop(*shop.db, shop.cashierId);
        QElapsedTimer timer;
        timer.start();
        const auto last = shop.reports->lastDay();
        const auto tables = reportTables(*shop.reports, {last.addDays(-364), last}, {u"Toko"_s});
        const auto read = timer.restart();
        const auto xlsx = toXlsx(tables).value();
        const auto wrote = timer.restart();
        const auto ods = toOds(tables).value();
        qInfo() << "baca" << read << "ms, xlsx" << wrote << "ms" << xlsx.size() / 1024 << "KB, ods" << timer.elapsed() << "ms" << ods.size() / 1024 << "KB, baris"
                << tables[4].rows.size();
        QVERIFY(tables[4].rows.size() > 90'000);
        QVERIFY(read + wrote < 10'000);
    }

    void contohUntukExcel()
    {
        const auto folder = qEnvironmentVariable("KASIRSTOK_EXPORT_DIR");
        if (folder.isEmpty())
            QSKIP("Hanya untuk tools/check-excel.ps1");
        Shop shop;
        shop.seedMockItems();
        shop.sampleDay();
        const auto tables = reportTables(*shop.reports, kDay, {u"Toko Berkah"_s});
        const auto save = [&](const QString &name, const QByteArray &data) {
            QFile file(folder + u'/' + name);
            QVERIFY(file.open(QIODevice::WriteOnly) && file.write(data) == data.size());
        };
        save(u"laporan.xlsx"_s, toXlsx(tables).value());
        save(u"laporan.ods"_s, toOds(tables).value());
        save(u"laporan.csv"_s, toCsv(tables.last(), {QLocale::system().decimalPoint() == ","_L1 ? u';' : u',', QLocale::system().decimalPoint().front()}));
        save(u"laporan.html"_s, toHtml(u"Laporan 23 Desember 2026"_s, tables, u"id"_s));
        const auto items = itemTable(*shop.catalog);
        save(u"barang.xlsx"_s, toXlsx({items}).value());
        save(u"barang.ods"_s, toOds({items}).value());
        save(u"barang.csv"_s, toCsv(items, {QLocale::system().decimalPoint() == ","_L1 ? u';' : u',', QLocale::system().decimalPoint().front()}));
    }
};

QTEST_GUILESS_MAIN(TstExport)
#include "tst_export.moc"
