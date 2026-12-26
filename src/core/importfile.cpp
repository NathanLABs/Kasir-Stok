#include "core/importfile.h"

#include "core/zipfile.h"

#include <QHash>
#include <QRegularExpression>
#include <QSet>
#include <QStringDecoder>
#include <QXmlStreamReader>

#include <windows.h>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kMostRows = 10'000;
constexpr int kMostColumns = 200;

bool isBlank(const QList<SheetText> &cells)
{
    return std::all_of(cells.begin(), cells.end(), [](const SheetText &cell) { return cell.text.trimmed().isEmpty(); });
}

std::optional<QString> decoded(const QByteArray &content)
{
    if (content.startsWith("\xFF\xFE") || content.startsWith("\xFE\xFF"))
        return QString(QStringDecoder(QStringConverter::Utf16)(content));
    if (content.first(qMin<qsizetype>(content.size(), 4096)).contains('\0'))
        return {};
    QStringDecoder utf8(QStringConverter::Utf8);
    QString text = utf8(content);
    if (!utf8.hasError())
        return text;
    // Excel lama menyimpan CSV sebagai Windows-1252
    text.resize(content.size());
    text.resize(MultiByteToWideChar(1252, 0, content.constData(), int(content.size()), reinterpret_cast<wchar_t *>(text.data()), int(text.size())));
    return text;
}

QChar separatorOf(QStringView line)
{
    QChar best = u';';
    qsizetype most = 0;
    for (const QChar c : {u';', u',', u'\t'}) {
        qsizetype count = 0;
        bool quoted = false;
        for (const QChar x : line) {
            quoted ^= x == u'"';
            count += !quoted && x == c;
        }
        if (count > most) {
            most = count;
            best = c;
        }
    }
    return best;
}

Result<QList<SheetRow>> readCsv(const QByteArray &content)
{
    const auto whole = decoded(content);
    if (!whole)
        return ErrorCode::ImportUnreadable;
    QStringView text = *whole;
    if (text.startsWith(QChar::ByteOrderMark))
        text = text.sliced(1);
    const auto lineEnd = [&] {
        const auto end = text.indexOf(u'\n');
        return end < 0 ? text.size() : end;
    };
    QChar separator = separatorOf(text.first(lineEnd()));
    if (text.startsWith(u"sep=", Qt::CaseInsensitive) && text.size() > 4) {
        separator = text[4];
        text = text.sliced(qMin(lineEnd() + 1, text.size()));
    }

    QList<SheetRow> rows;
    SheetRow row{1, {}};
    QString cell;
    bool quoted = false;
    const auto endCell = [&] {
        if (cell.size() > 1 && cell[0] == u'\'' && u"=+-@\t"_s.contains(cell[1])) // tanda kutip pengaman dari ekspor CSV
            cell.remove(0, 1);
        row.cells << SheetText{cell};
        cell.clear();
    };
    const auto endRow = [&] {
        endCell();
        const int line = row.line;
        if (row.cells.size() > kMostColumns)
            row.cells.resize(kMostColumns);
        if (!isBlank(row.cells))
            rows << row;
        row = {line + 1, {}};
    };
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (quoted) {
            if (c == u'"' && i + 1 < text.size() && text[i + 1] == u'"') {
                cell += c;
                ++i;
            } else if (c == u'"') {
                quoted = false;
            } else if (c != u'\r') {
                cell += c;
            }
        } else if (c == u'"' && cell.isEmpty()) {
            quoted = true;
        } else if (c == separator) {
            endCell();
        } else if (c == u'\n') {
            endRow();
            if (rows.size() > kMostRows + 1)
                return ErrorCode::ImportTooLarge;
        } else if (c != u'\r') {
            cell += c;
        }
    }
    if (!cell.isEmpty() || !row.cells.isEmpty())
        endRow();
    if (rows.size() > kMostRows + 1)
        return ErrorCode::ImportTooLarge;
    return rows;
}

// teks di dalam <si> atau <is>, tanpa cara bacanya (rPh)
QString richText(QXmlStreamReader &xml)
{
    QString text;
    const auto end = xml.name().toString();
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::EndElement && xml.name() == end)
            break;
        if (token != QXmlStreamReader::StartElement)
            continue;
        if (xml.name() == "rPh"_L1)
            xml.skipCurrentElement();
        else if (xml.name() == "t"_L1)
            text += xml.readElementText();
    }
    return text;
}

int columnOf(QStringView place)
{
    int column = 0;
    for (const QChar c : place) {
        if (c < u'A' || c > u'Z')
            break;
        column = column * 26 + (c.unicode() - u'A' + 1);
        if (column > 20'000)
            break;
    }
    return column - 1;
}

// lembar yang terbuka waktu filenya disimpan
QString sheetPath(const ZipReader &zip, SheetInfo &info)
{
    const auto book = zip.read(u"xl/workbook.xml"_s), relations = zip.read(u"xl/_rels/workbook.xml.rels"_s);
    if (!book || !relations)
        return {};
    QString id;
    int open = 0, index = 0, visible = 0;
    for (QXmlStreamReader xml(*book); !xml.atEnd();) {
        if (xml.readNext() != QXmlStreamReader::StartElement)
            continue;
        const auto attributes = xml.attributes();
        if (xml.name() == "workbookView"_L1)
            open = attributes.value("activeTab"_L1).toInt();
        if (xml.name() != "sheet"_L1)
            continue;
        const bool wanted = index++ == open;
        if (attributes.value("state"_L1).contains("idden"_L1))
            continue;
        if (++visible > 1 && !wanted)
            continue;
        info.name = attributes.value("name"_L1).toString();
        for (const auto &attribute : attributes) {
            if (attribute.name() == "id"_L1)
                id = attribute.value().toString();
        }
    }
    info.others = qMax(0, visible - 1);
    for (QXmlStreamReader xml(*relations); !xml.atEnd();) {
        if (xml.readNext() == QXmlStreamReader::StartElement && xml.attributes().value("Id"_L1) == id && !id.isEmpty()) {
            const auto target = xml.attributes().value("Target"_L1).toString();
            return target.startsWith(u'/') ? target.sliced(1) : u"xl/"_s + target;
        }
    }
    return {};
}

bool isDateFormat(int id, QString code)
{
    if (code.isEmpty())
        return (id >= 14 && id <= 22) || (id >= 27 && id <= 36) || (id >= 45 && id <= 47) || (id >= 50 && id <= 58);
    static const QRegularExpression literal(u"\"[^\"]*\"|\\\\.|_.|\\*.|\\[[^\\]]*\\]"_s), parts(u"[ymdhs]"_s, QRegularExpression::CaseInsensitiveOption);
    code = code.remove(literal).section(u';', 0, 0);
    return code.compare("general"_L1, Qt::CaseInsensitive) != 0 && code.contains(parts);
}

QSet<int> dateStyles(const QByteArray &styles)
{
    QHash<int, QString> codes;
    QSet<int> dates;
    bool cells = false;
    int index = 0;
    for (QXmlStreamReader xml(styles); !xml.atEnd();) {
        const auto token = xml.readNext();
        if (xml.name() == "cellXfs"_L1 && (token == QXmlStreamReader::StartElement || token == QXmlStreamReader::EndElement))
            cells = token == QXmlStreamReader::StartElement;
        if (token != QXmlStreamReader::StartElement)
            continue;
        const int id = xml.attributes().value("numFmtId"_L1).toInt();
        if (xml.name() == "numFmt"_L1)
            codes.insert(id, xml.attributes().value("formatCode"_L1).toString());
        else if (cells && xml.name() == "xf"_L1 && isDateFormat(id, codes.value(id)))
            dates.insert(index);
        index += cells && xml.name() == "xf"_L1;
    }
    return dates;
}

Result<QList<SheetRow>> readXlsx(const QByteArray &content, SheetInfo &info)
{
    const ZipReader zip(content);
    const auto path = zip.ok() ? sheetPath(zip, info) : QString();
    const auto sheet = path.isEmpty() ? std::nullopt : zip.read(path);
    if (!sheet)
        return ErrorCode::ImportUnreadable;

    QStringList shared;
    if (const auto strings = zip.read(u"xl/sharedStrings.xml"_s)) {
        for (QXmlStreamReader xml(*strings); !xml.atEnd();) {
            if (xml.readNext() == QXmlStreamReader::StartElement && xml.name() == "si"_L1)
                shared << richText(xml);
        }
    }

    const auto dates = dateStyles(zip.read(u"xl/styles.xml"_s).value_or(QByteArray()));

    QList<SheetRow> rows;
    SheetRow row;
    int column = -1;
    QString type;
    bool date = false;
    QXmlStreamReader xml(*sheet);
    while (!xml.atEnd()) {
        const auto token = xml.readNext();
        if (token == QXmlStreamReader::EndElement && xml.name() == "row"_L1) {
            if (!isBlank(row.cells))
                rows << row;
            if (rows.size() > kMostRows + 1)
                return ErrorCode::ImportTooLarge;
        }
        if (token != QXmlStreamReader::StartElement)
            continue;
        const auto name = xml.name();
        if (name == "row"_L1) {
            const auto line = xml.attributes().value("r"_L1).toInt();
            row = {line > 0 ? line : row.line + 1, {}};
            column = -1;
        } else if (name == "c"_L1) {
            const auto place = xml.attributes().value("r"_L1);
            column = place.isEmpty() ? column + 1 : columnOf(place);
            type = xml.attributes().value("t"_L1).toString();
            date = type == "d"_L1 || (type.isEmpty() || type == "n"_L1 ? dates.contains(xml.attributes().value("s"_L1).toInt()) : false);
        } else if ((name == "v"_L1 || name == "is"_L1) && column >= 0 && column < kMostColumns) {
            const bool inlined = name == "is"_L1;
            auto text = inlined ? richText(xml) : xml.readElementText();
            const bool number = !inlined && (type.isEmpty() || type == "n"_L1);
            if (type == "s"_L1)
                text = shared.value(text.toInt());
            while (row.cells.size() <= column)
                row.cells << SheetText();
            row.cells[column] = {text, number, date};
        }
    }
    if (xml.hasError())
        return {ErrorCode::ImportUnreadable, {}, xml.errorString()};
    return rows;
}

} // namespace

Result<QList<SheetRow>> readSheet(const QByteArray &content, const QString &, SheetInfo *info)
{
    if (content.startsWith("\xD0\xCF\x11\xE0"))
        return ErrorCode::ImportOldExcel;
    SheetInfo found;
    auto rows = content.startsWith("PK") ? readXlsx(content, found) : readCsv(content);
    if (info)
        *info = found;
    if (rows.ok() && rows.value().isEmpty())
        return ErrorCode::ImportEmpty;
    return rows;
}

} // namespace ks
