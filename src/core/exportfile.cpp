#include "core/exportfile.h"

#include "core/quantity.h"
#include "core/zipfile.h"

using namespace Qt::StringLiterals;

namespace ks {

namespace {

using Kind = Cell::Kind;

QString plainQty(Milli qty, QChar decimal)
{
    const Milli size = qAbs(qty);
    auto text = QString::number(size / 1000);
    if (const auto rest = size % 1000) {
        auto digits = QString::number(rest).rightJustified(3, u'0');
        while (digits.endsWith(u'0'))
            digits.chop(1);
        text += decimal + digits;
    }
    return qty < 0 ? u'-' + text : text;
}

QString dayFraction(qint64 seconds)
{
    constexpr qint64 kDay = 86'400;
    auto text = u"0."_s;
    qint64 rest = seconds % kDay;
    for (int i = 0; i < 17; ++i) {
        rest *= 10;
        text += QChar(u'0' + char16_t(rest / kDay));
        rest %= kDay;
    }
    return text;
}

QByteArray xml(const QString &text)
{
    QString clean;
    clean.reserve(text.size());
    for (const QChar c : text) {
        switch (c.unicode()) {
        case u'&': clean += "&amp;"_L1; break;
        case u'<': clean += "&lt;"_L1; break;
        case u'>': clean += "&gt;"_L1; break;
        case u'"': clean += "&quot;"_L1; break;
        case u'\t': case u'\n': case u'\r': clean += c; break;
        default:
            if (c.unicode() >= 0x20 && c.unicode() < 0xfffe)
                clean += c;
        }
    }
    return clean.toUtf8();
}

// aturan nama lembar Excel
QStringList sheetNames(const QList<SheetTable> &tables)
{
    QStringList names;
    for (const auto &table : tables) {
        QString name;
        for (const QChar c : table.name) {
            if (!u"[]:*?/\\"_s.contains(c) && c.unicode() >= 0x20)
                name += c;
        }
        while (name.startsWith(u'\''))
            name.remove(0, 1);
        name = name.simplified().left(31);
        while (name.endsWith(u'\'') || name.endsWith(u' '))
            name.chop(1);
        if (name.isEmpty())
            name = u"1"_s;
        auto unique = name;
        for (int i = 2; names.contains(unique, Qt::CaseInsensitive); ++i) {
            const auto suffix = u" (%1)"_s.arg(i);
            unique = name.left(31 - suffix.size()) + suffix;
        }
        names << unique;
    }
    return names;
}

QList<int> columnWidths(const SheetTable &table)
{
    QList<int> widths;
    for (const auto &header : table.headers)
        widths << int(header.size());
    for (const auto &row : table.rows) {
        for (qsizetype i = 0; i < qMin(row.size(), widths.size()); ++i) {
            const auto &cell = row[i];
            const int size = cell.kind == Kind::Text ? int(cell.text.size())
                : cell.kind == Kind::Date            ? 10
                : cell.kind == Kind::Time            ? 5
                                                     : int(QString::number(cell.number).size() * 4 / 3 + 1);
            widths[i] = qMax(widths[i], size);
        }
    }
    for (auto &width : widths)
        width = qBound(8, width + 2, 60);
    return widths;
}

QByteArray columnName(qsizetype index)
{
    QByteArray name;
    for (qsizetype i = index + 1; i > 0; i = (i - 1) / 26)
        name.prepend(char('A' + (i - 1) % 26));
    return name;
}

enum XlsxStyle { Header = 1, Money, Date, Time, Text };

QByteArray xlsxCell(const Cell &cell, const QByteArray &place)
{
    const auto start = [&](int style) { return "<c r=\""_ba + place + "\" s=\"" + QByteArray::number(style) + '"'; };
    const auto number = [&](int style, const QByteArray &value) { return start(style) + "><v>" + value + "</v></c>"; };
    switch (cell.kind) {
    case Kind::Empty: return {};
    case Kind::Text: return start(Text) + " t=\"inlineStr\"><is><t xml:space=\"preserve\">" + xml(cell.text) + "</t></is></c>";
    case Kind::Count: return number(0, QByteArray::number(cell.number));
    case Kind::Money: return number(Money, QByteArray::number(cell.number));
    case Kind::Quantity: return number(0, plainQty(cell.number, u'.').toLatin1());
    case Kind::Date: return number(Date, QByteArray::number(QDate(1899, 12, 30).daysTo(cell.date())));
    case Kind::Time: return number(Time, dayFraction(cell.number).toLatin1());
    }
    return {};
}

QByteArray xlsxSheet(const SheetTable &table)
{
    QByteArray out = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"
                     "<worksheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\"><sheetViews><sheetView workbookViewId=\"0\">"
                     "<pane ySplit=\"1\" topLeftCell=\"A2\" activePane=\"bottomLeft\" state=\"frozen\"/></sheetView></sheetViews><cols>"_ba;
    const auto widths = columnWidths(table);
    QByteArrayList columns;
    for (qsizetype i = 0; i < widths.size(); ++i) {
        const auto at = QByteArray::number(i + 1);
        out += "<col min=\"" + at + "\" max=\"" + at + "\" width=\"" + QByteArray::number(widths[i]) + "\" customWidth=\"1\"/>";
        columns << columnName(i);
    }
    out += "</cols><sheetData><row r=\"1\">";
    for (qsizetype i = 0; i < table.headers.size(); ++i)
        out += "<c r=\"" + columns[i] + "1\" s=\"1\" t=\"inlineStr\"><is><t xml:space=\"preserve\">" + xml(table.headers[i]) + "</t></is></c>";
    out += "</row>";
    int line = 1;
    for (const auto &row : table.rows) {
        const auto at = QByteArray::number(++line);
        out += "<row r=\"" + at + "\">";
        for (qsizetype i = 0; i < qMin(row.size(), columns.size()); ++i)
            out += xlsxCell(row[i], columns[i] + at);
        out += "</row>";
    }
    return out + "</sheetData></worksheet>";
}

QByteArray odsCell(const Cell &cell)
{
    const auto value = [](const char *style, const QString &type, const QByteArray &attribute, const QByteArray &shown) {
        return "<table:table-cell"_ba + (style ? " table:style-name=\""_ba + style + '"' : QByteArray()) + " office:value-type=\"" + type.toLatin1() + "\" office:" + attribute + "\"><text:p>" + shown
            + "</text:p></table:table-cell>";
    };
    const auto number = [&](const char *style, const QByteArray &plain) { return value(style, u"float"_s, "value=\"" + plain, plain); };
    switch (cell.kind) {
    case Kind::Empty: return "<table:table-cell/>";
    case Kind::Text: return "<table:table-cell office:value-type=\"string\"><text:p>" + xml(cell.text.simplified()) + "</text:p></table:table-cell>";
    case Kind::Count: return number(nullptr, QByteArray::number(cell.number));
    case Kind::Money: return number("uang", QByteArray::number(cell.number));
    case Kind::Quantity: return number(nullptr, plainQty(cell.number, u'.').toLatin1());
    case Kind::Date: return value("tanggal", u"date"_s, "date-value=\"" + cell.date().toString(Qt::ISODate).toLatin1(), cell.date().toString(u"dd/MM/yyyy"_s).toLatin1());
    case Kind::Time: return value("jam", u"time"_s, "time-value=\"" + cell.clock().toString(u"'PT'HH'H'mm'M'ss'S'"_s).toLatin1(), cell.clock().toString(u"HH:mm"_s).toLatin1());
    }
    return {};
}

} // namespace

QString cellText(const Cell &cell, const QString &language)
{
    switch (cell.kind) {
    case Kind::Empty: return {};
    case Kind::Text: return cell.text;
    case Kind::Count:
    case Kind::Money: return formatRupiah(cell.number);
    case Kind::Quantity: return formatQty(cell.number);
    case Kind::Date: return cell.date().toString(u"dd/MM/yyyy"_s);
    case Kind::Time: return cell.clock().toString(language == "en"_L1 ? u"HH:mm"_s : u"HH.mm"_s);
    }
    return {};
}

QByteArray toCsv(const SheetTable &table, const CsvStyle &style)
{
    QString out(QChar::ByteOrderMark);
    const auto quoted = [&](QString text) {
        const bool special = text.contains(style.separator) || text.contains(u'"') || text.contains(u'\n') || text.contains(u'\r');
        return special ? u'"' + text.replace(u'"', "\"\""_L1) + u'"' : text;
    };
    // supaya tidak dijalankan Excel sebagai rumus
    const auto safe = [](const QString &text) { return !text.isEmpty() && u"=+-@\t\r"_s.contains(text.front()) ? u'\'' + text : text; };
    QStringList line;
    for (const auto &header : table.headers)
        line << quoted(safe(header));
    out += line.join(style.separator) + "\r\n"_L1;
    for (const auto &row : table.rows) {
        line.clear();
        for (const auto &cell : row) {
            switch (cell.kind) {
            case Kind::Empty: line << QString(); break;
            case Kind::Text: line << quoted(safe(cell.text)); break;
            case Kind::Count:
            case Kind::Money: line << QString::number(cell.number); break;
            case Kind::Quantity: line << quoted(plainQty(cell.number, style.decimal)); break;
            case Kind::Date: line << cell.date().toString(Qt::ISODate); break;
            case Kind::Time: line << cell.clock().toString(u"HH:mm"_s); break;
            }
        }
        out += line.join(style.separator) + "\r\n"_L1;
    }
    return out.toUtf8();
}

QByteArray toHtml(const QString &title, const QList<SheetTable> &tables, const QString &language)
{
    QByteArray out = "<!DOCTYPE html>\n<html lang=\""_ba + xml(language) + "\"><head><meta charset=\"utf-8\"><meta name=\"viewport\" content=\"width=device-width\"><title>"
        + xml(title) + "</title><style>body{font:15px/1.5 system-ui,sans-serif;color:#15332a;margin:24px auto;max-width:1000px;padding:0 16px}"
        "h1{font-size:24px}h2{font-size:18px;margin:28px 0 8px}table{border-collapse:collapse;width:100%}"
        "th{background:#e4eee8;text-align:left}th,td{padding:6px 10px;border-bottom:1px solid #cfdcd5}.n{text-align:right;white-space:nowrap}"
        "@media print{body{margin:0;max-width:none}thead{display:table-header-group}}</style></head><body><h1>" + xml(title) + "</h1>\n";
    for (const auto &table : tables) {
        out += "<h2>" + xml(table.name) + "</h2><table><thead><tr>";
        const auto isNumber = [&](qsizetype column) {
            const auto kind = column < table.rows.value(0).size() ? table.rows[0][column].kind : Kind::Text;
            return kind == Kind::Count || kind == Kind::Money || kind == Kind::Quantity;
        };
        for (qsizetype i = 0; i < table.headers.size(); ++i)
            out += (isNumber(i) ? "<th class=\"n\">" : "<th>") + xml(table.headers[i]) + "</th>";
        out += "</tr></thead><tbody>\n";
        for (const auto &row : table.rows) {
            out += "<tr>";
            for (const auto &cell : row) {
                const bool number = cell.kind == Kind::Count || cell.kind == Kind::Money || cell.kind == Kind::Quantity;
                out += (number ? "<td class=\"n\">" : "<td>") + xml(cellText(cell, language)) + "</td>";
            }
            out += "</tr>\n";
        }
        out += "</tbody></table>\n";
    }
    return out + "</body></html>\n";
}

Result<QByteArray> toXlsx(const QList<SheetTable> &tables)
{
    const auto head = "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>\n"_ba;
    const auto names = sheetNames(tables);
    QByteArray types, sheets, relations;
    QList<ZipEntry> files;
    for (qsizetype i = 0; i < tables.size(); ++i) {
        const auto id = QByteArray::number(i + 1);
        types += "<Override PartName=\"/xl/worksheets/sheet" + id + ".xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.worksheet+xml\"/>";
        sheets += "<sheet name=\"" + xml(names[i]) + "\" sheetId=\"" + id + "\" r:id=\"rId" + id + "\"/>";
        relations += "<Relationship Id=\"rId" + id + "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/worksheet\" Target=\"worksheets/sheet" + id + ".xml\"/>";
        files << ZipEntry{u"xl/worksheets/sheet%1.xml"_s.arg(i + 1), xlsxSheet(tables[i])};
    }
    relations += "<Relationship Id=\"rId" + QByteArray::number(tables.size() + 1) + "\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/styles\" Target=\"styles.xml\"/>";
    const auto xf = [](int format, const char *more = "") { return "<xf numFmtId=\"" + QByteArray::number(format) + "\" fontId=\"0\" fillId=\"0\" borderId=\"0\" xfId=\"0\" applyNumberFormat=\"1\"" + more + "/>"; };
    files.prepend({u"xl/styles.xml"_s,
                   head + "<styleSheet xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\"><fonts count=\"2\"><font><sz val=\"11\"/><name val=\"Calibri\"/></font>"
                          "<font><b/><sz val=\"11\"/><name val=\"Calibri\"/></font></fonts><fills count=\"3\"><fill><patternFill patternType=\"none\"/></fill><fill><patternFill patternType=\"gray125\"/></fill>"
                          "<fill><patternFill patternType=\"solid\"><fgColor rgb=\"FFE4EEE8\"/><bgColor indexed=\"64\"/></patternFill></fill></fills>"
                          "<borders count=\"1\"><border><left/><right/><top/><bottom/><diagonal/></border></borders>"
                          "<cellStyleXfs count=\"1\"><xf numFmtId=\"0\" fontId=\"0\" fillId=\"0\" borderId=\"0\"/></cellStyleXfs><cellXfs count=\"6\">" + xf(0)
                       + "<xf numFmtId=\"0\" fontId=\"1\" fillId=\"2\" borderId=\"0\" xfId=\"0\" applyFont=\"1\" applyFill=\"1\"/>" + xf(3) + xf(14) + xf(20) + xf(49)
                       + "</cellXfs><cellStyles count=\"1\"><cellStyle name=\"Normal\" xfId=\"0\" builtinId=\"0\"/></cellStyles></styleSheet>"});
    files.prepend({u"xl/_rels/workbook.xml.rels"_s, head + "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\">" + relations + "</Relationships>"});
    files.prepend({u"xl/workbook.xml"_s, head + "<workbook xmlns=\"http://schemas.openxmlformats.org/spreadsheetml/2006/main\" xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><sheets>" + sheets + "</sheets></workbook>"});
    files.prepend({u"_rels/.rels"_s, head + "<Relationships xmlns=\"http://schemas.openxmlformats.org/package/2006/relationships\"><Relationship Id=\"rId1\" Type=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships/officeDocument\" Target=\"xl/workbook.xml\"/></Relationships>"});
    files.prepend({u"[Content_Types].xml"_s, head + "<Types xmlns=\"http://schemas.openxmlformats.org/package/2006/content-types\"><Default Extension=\"rels\" ContentType=\"application/vnd.openxmlformats-package.relationships+xml\"/><Default Extension=\"xml\" ContentType=\"application/xml\"/>"
                                                    "<Override PartName=\"/xl/workbook.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.sheet.main+xml\"/>"
                                                    "<Override PartName=\"/xl/styles.xml\" ContentType=\"application/vnd.openxmlformats-officedocument.spreadsheetml.styles+xml\"/>" + types + "</Types>"});
    return writeZip(files);
}

Result<QByteArray> toOds(const QList<SheetTable> &tables)
{
    const auto type = "application/vnd.oasis.opendocument.spreadsheet"_ba;
    const auto names = sheetNames(tables);
    QByteArray body, columns;
    int style = 0;
    for (qsizetype i = 0; i < tables.size(); ++i) {
        const auto &table = tables[i];
        body += "<table:table table:name=\"" + xml(names[i]) + "\">";
        for (const int width : columnWidths(table)) {
            const auto name = "kolom" + QByteArray::number(++style);
            columns += "<style:style style:name=\"" + name + "\" style:family=\"table-column\"><style:table-column-properties style:column-width=\"" + QByteArray::number(width * 2) + "mm\"/></style:style>";
            body += "<table:table-column table:style-name=\"" + name + "\"/>";
        }
        body += "<table:table-header-rows><table:table-row>";
        for (const auto &header : table.headers)
            body += "<table:table-cell table:style-name=\"kepala\" office:value-type=\"string\"><text:p>" + xml(header) + "</text:p></table:table-cell>";
        body += "</table:table-row></table:table-header-rows>";
        for (const auto &row : table.rows) {
            body += "<table:table-row>";
            for (const auto &cell : row)
                body += odsCell(cell);
            body += "</table:table-row>";
        }
        body += "</table:table>";
    }
    const auto spaces = "xmlns:office=\"urn:oasis:names:tc:opendocument:xmlns:office:1.0\" xmlns:table=\"urn:oasis:names:tc:opendocument:xmlns:table:1.0\""
                        " xmlns:text=\"urn:oasis:names:tc:opendocument:xmlns:text:1.0\" xmlns:style=\"urn:oasis:names:tc:opendocument:xmlns:style:1.0\""
                        " xmlns:fo=\"urn:oasis:names:tc:opendocument:xmlns:xsl-fo-compatible:1.0\" xmlns:number=\"urn:oasis:names:tc:opendocument:xmlns:datastyle:1.0\""
                        " office:version=\"1.3\""_ba;
    const auto cellStyle = [](const char *name, const char *data) { return "<style:style style:name=\""_ba + name + "\" style:family=\"table-cell\" style:data-style-name=\"" + data + "\"/>"; };
    const auto content = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<office:document-content " + spaces + "><office:automatic-styles>"
        "<number:number-style style:name=\"N2\"><number:number number:decimal-places=\"0\" number:min-integer-digits=\"1\" number:grouping=\"true\"/></number:number-style>"
        "<number:date-style style:name=\"N3\"><number:day number:style=\"long\"/><number:text>/</number:text><number:month number:style=\"long\"/><number:text>/</number:text><number:year number:style=\"long\"/></number:date-style>"
        "<number:time-style style:name=\"N4\"><number:hours number:style=\"long\"/><number:text>:</number:text><number:minutes number:style=\"long\"/></number:time-style>"
        "<style:style style:name=\"kepala\" style:family=\"table-cell\"><style:table-cell-properties fo:background-color=\"#e4eee8\"/><style:text-properties fo:font-weight=\"bold\"/></style:style>"
        + cellStyle("uang", "N2") + cellStyle("tanggal", "N3") + cellStyle("jam", "N4") + columns
        + "</office:automatic-styles><office:body><office:spreadsheet>" + body + "</office:spreadsheet></office:body></office:document-content>";
    const auto manifest = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n<manifest:manifest xmlns:manifest=\"urn:oasis:names:tc:opendocument:xmlns:manifest:1.0\" manifest:version=\"1.3\">"
        "<manifest:file-entry manifest:full-path=\"/\" manifest:version=\"1.3\" manifest:media-type=\"" + type + "\"/>"
        "<manifest:file-entry manifest:full-path=\"content.xml\" manifest:media-type=\"text/xml\"/></manifest:manifest>";
    return writeZip({{u"mimetype"_s, type, true}, {u"META-INF/manifest.xml"_s, manifest}, {u"content.xml"_s, content}});
}

} // namespace ks
