#include "app/export/tablepages.h"

#include "app/ui/theme.h"
#include "core/exportfile.h"

#include <QBuffer>
#include <QCoreApplication>
#include <QFontMetrics>
#include <QPainter>
#include <QPdfWriter>
#include <QTextLayout>

#include <numeric>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

namespace {

constexpr QSize kPaper(5950, 8420);
constexpr int kMargin = 425;
constexpr int kFooter = 250;
constexpr int kPadding = 45;
constexpr int kTitle = 170;
constexpr int kHeading = 125;
constexpr int kWidest = 1900;
constexpr int kLongestWord = 900;

struct PageText
{
    Q_DECLARE_TR_FUNCTIONS(TablePages)
};

QFont fontOf(int size, int weight)
{
    auto font = theme::font(size, weight);
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}

int lineOf(int size)
{
    return size * 14 / 10;
}

QStringList wrapped(const QString &text, const QFont &font, int width)
{
    if (text.isEmpty() || QFontMetrics(font).horizontalAdvance(text) <= width)
        return {text};
    QStringList lines;
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    QTextLayout layout(text, font);
    layout.setTextOption(option);
    layout.beginLayout();
    for (auto line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width);
        lines << text.sliced(line.textStart(), line.textLength()).trimmed();
    }
    layout.endLayout();
    return lines;
}

bool isNumber(Cell::Kind kind)
{
    return kind == Cell::Kind::Count || kind == Cell::Kind::Money || kind == Cell::Kind::Quantity;
}

} // namespace

TablePages::TablePages(const QString &title, const QList<SheetTable> &tables, const QString &language)
    : m_title(title), m_tables(tables), m_language(language), m_size(kPaper)
{
    bool wide = false;
    for (const auto &table : tables) {
        m_grids << measure(table);
        const auto &columns = m_grids.last().columns;
        const int least = std::accumulate(columns.begin(), columns.end(), 0, [](int sum, const Column &column) { return sum + column.least; });
        wide = wide || columns.size() > 11 || least > roomFor(m_grids.last());
    }
    if (wide)
        m_size = kPaper.transposed();
    for (qsizetype i = 0; i < tables.size(); ++i) {
        auto &grid = m_grids[i];
        setWidths(grid);
        grid.headHeight = rowHeight(grid, tables[i].headers, 700);
        for (const auto &row : tables[i].rows)
            grid.heights << rowHeight(grid, textsOf(row), 400);
    }
    arrange();
}

QStringList TablePages::textsOf(const QList<Cell> &row) const
{
    QStringList texts;
    for (const auto &cell : row)
        texts << cellText(cell, m_language);
    return texts;
}

TablePages::Grid TablePages::measure(const SheetTable &table) const
{
    Grid grid;
    grid.font = table.headers.size() > 7 ? 78 : 95;
    const QFontMetrics plain(fontOf(grid.font, 400)), bold(fontOf(grid.font, 700));
    for (const auto &header : table.headers) {
        Column column;
        for (const auto &part : header.split(u' '))
            column.least = qMax(column.least, bold.horizontalAdvance(part) + 4);
        column.natural = bold.horizontalAdvance(header) + 4;
        grid.columns << column;
    }
    for (const auto &row : table.rows) {
        for (qsizetype i = 0; i < qMin(row.size(), grid.columns.size()); ++i) {
            auto &column = grid.columns[i];
            const auto text = cellText(row[i], m_language);
            const int width = plain.horizontalAdvance(text) + 4;
            column.natural = qMax(column.natural, qMin(width, kWidest));
            column.solid = column.solid || (row[i].kind != Cell::Kind::Text && row[i].kind != Cell::Kind::Empty);
            if (width <= column.least)
                continue;
            for (const auto &word : QStringView(text).split(u' ')) // kata, angka, dan barcode jangan patah
                column.least = qMax(column.least, qMin(plain.horizontalAdvance(word.toString()) + 4, kLongestWord));
            column.right = column.right || isNumber(row[i].kind);
        }
    }
    return grid;
}

int TablePages::roomFor(const Grid &grid) const
{
    return m_size.width() - 2 * kMargin - 2 * kPadding * int(grid.columns.size());
}

void TablePages::setWidths(Grid &grid) const
{
    const int room = roomFor(grid);
    int needed = 0, least = 0, solid = 0;
    for (const auto &column : grid.columns) {
        needed += column.natural;
        least += column.least;
        solid += column.solid ? column.least : 0;
    }
    int left = kMargin;
    for (auto &column : grid.columns) {
        if (needed <= room)
            column.width = column.natural + (room - needed) / int(grid.columns.size());
        else if (least < room)
            column.width = column.least + int(qint64(column.natural - column.least) * (room - least) / (needed - least));
        else if (solid >= room)
            column.width = int(qint64(column.least) * room / least);
        else // terlalu sempit: yang mengalah kolom tulisannya, bukan angkanya
            column.width = column.solid ? column.least : int(qint64(column.least) * (room - solid) / (least - solid));
        column.left = left + kPadding;
        left += column.width + 2 * kPadding;
    }
}

int TablePages::rowHeight(const Grid &grid, const QStringList &texts, int weight) const
{
    const auto font = fontOf(grid.font, weight);
    qsizetype lines = 1;
    for (qsizetype i = 0; i < qMin(texts.size(), grid.columns.size()); ++i)
        lines = qMax(lines, wrapped(texts[i], font, grid.columns[i].width).size());
    return int(lines) * lineOf(grid.font) + 2 * kPadding;
}

void TablePages::arrange()
{
    const int bottom = m_size.height() - kMargin - kFooter;
    int y = kMargin + lineOf(kTitle) + 80;
    m_pages << QList<Part>();
    for (qsizetype i = 0; i < m_tables.size(); ++i) {
        const auto &grid = m_grids[i];
        const int heading = m_tables[i].name == m_title ? 0 : lineOf(kHeading) + 60;
        if (y > kMargin + heading && y + heading + grid.headHeight + grid.heights.value(0) > bottom) {
            m_pages << QList<Part>();
            y = kMargin;
        }
        Part part{i, 0, 0, y, heading > 0};
        y += heading + grid.headHeight;
        for (qsizetype row = 0; row < grid.heights.size(); ++row) {
            if (y + grid.heights[row] > bottom && row > part.first) {
                part.last = row;
                m_pages.last() << part;
                m_pages << QList<Part>();
                part = {i, row, row, kMargin, false};
                y = kMargin + grid.headHeight;
            }
            y += grid.heights[row];
        }
        part.last = grid.heights.size();
        m_pages.last() << part;
        y += 200;
    }
}

int TablePages::paintRow(QPainter &p, const Grid &grid, const QStringList &texts, int weight, int top, int height) const
{
    const auto font = fontOf(grid.font, weight);
    p.setFont(font);
    p.setPen(theme::color(Token::Ink));
    for (qsizetype i = 0; i < qMin(texts.size(), grid.columns.size()); ++i) {
        const auto &column = grid.columns[i];
        int y = top + kPadding;
        for (const auto &line : wrapped(texts[i], font, column.width)) {
            if (!line.isEmpty())
                p.drawText(QRect(column.left, y, column.width, lineOf(grid.font)), (column.right ? Qt::AlignRight : Qt::AlignLeft) | Qt::AlignVCenter, line);
            y += lineOf(grid.font);
        }
    }
    return top + height;
}

void TablePages::paint(QPainter &p, int page) const
{
    const int width = m_size.width() - 2 * kMargin;
    p.setPen(theme::color(Token::Ink));
    if (page == 0) {
        p.setFont(fontOf(kTitle, 800));
        p.drawText(QRect(kMargin, kMargin, width, lineOf(kTitle)), Qt::AlignLeft | Qt::AlignVCenter, m_title);
    }
    for (const auto &part : m_pages[page]) {
        const auto &table = m_tables[part.table];
        const auto &grid = m_grids[part.table];
        int y = part.top;
        if (part.heading) {
            p.setPen(theme::color(Token::Ink));
            p.setFont(fontOf(kHeading, 700));
            p.drawText(QRect(kMargin, y, width, lineOf(kHeading)), Qt::AlignLeft | Qt::AlignVCenter, table.name);
            y += lineOf(kHeading) + 60;
        }
        p.fillRect(QRect(kMargin, y, width, grid.headHeight), theme::color(Token::Background));
        y = paintRow(p, grid, table.headers, 700, y, grid.headHeight);
        for (qsizetype row = part.first; row < part.last; ++row) {
            y = paintRow(p, grid, textsOf(table.rows[row]), 400, y, grid.heights[row]);
            p.fillRect(QRect(kMargin, y - 4, width, 4), theme::color(Token::Line));
        }
    }
    p.setPen(theme::color(Token::Soft));
    p.setFont(fontOf(85, 400));
    const QRect footer(kMargin, m_size.height() - kMargin - 120, width, 120);
    p.drawText(footer, Qt::AlignRight | Qt::AlignVCenter, PageText::tr("Halaman %1 dari %2").arg(page + 1).arg(count()));
    if (page > 0)
        p.drawText(footer.adjusted(0, 0, -width / 4, 0), Qt::AlignLeft | Qt::AlignVCenter, m_title);
}

QByteArray toPdf(const QString &title, const QList<SheetTable> &tables, const QString &language)
{
    const TablePages pages(title, tables, language);
    QByteArray pdf;
    QBuffer buffer(&pdf);
    buffer.open(QIODevice::WriteOnly);
    {
        QPdfWriter writer(&buffer);
        writer.setCreator(u"Kasir Stok"_s);
        writer.setTitle(title);
        writer.setResolution(720);
        const bool wide = pages.size().width() > pages.size().height();
        writer.setPageLayout(QPageLayout(QPageSize(QPageSize::A4), wide ? QPageLayout::Landscape : QPageLayout::Portrait, {}));
        QPainter painter(&writer);
        for (int page = 0; page < pages.count(); ++page) {
            if (page > 0)
                writer.newPage();
            pages.paint(painter, page);
        }
    }
    return pdf;
}

} // namespace ks
