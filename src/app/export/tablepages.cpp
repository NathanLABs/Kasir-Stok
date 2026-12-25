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
    for (const auto &table : tables) {
        if (table.headers.size() > 10)
            m_size = kPaper.transposed();
    }
    for (const auto &table : tables)
        m_grids << measure(table);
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
    QList<int> least, natural;
    for (const auto &header : table.headers) {
        int word = 0;
        for (const auto &part : header.split(u' '))
            word = qMax(word, bold.horizontalAdvance(part) + 4);
        least << word;
        natural << bold.horizontalAdvance(header) + 4;
        grid.columns << Column{};
    }
    for (const auto &row : table.rows) {
        for (qsizetype i = 0; i < qMin(row.size(), natural.size()); ++i) {
            const auto text = cellText(row[i], m_language);
            const int width = plain.horizontalAdvance(text) + 4;
            natural[i] = qMax(natural[i], qMin(width, kWidest));
            if (width <= least[i])
                continue;
            for (const auto &word : QStringView(text).split(u' ')) // kata, angka, dan barcode jangan patah
                least[i] = qMax(least[i], qMin(plain.horizontalAdvance(word.toString()) + 4, kLongestWord));
            grid.columns[i].right = grid.columns[i].right || isNumber(row[i].kind);
        }
    }
    const int room = m_size.width() - 2 * kMargin - 2 * kPadding * int(table.headers.size());
    const int needed = std::accumulate(natural.begin(), natural.end(), 0), minimum = std::accumulate(least.begin(), least.end(), 0);
    int left = kMargin;
    for (qsizetype i = 0; i < natural.size(); ++i) {
        const int width = needed <= room ? natural[i] + (room - needed) / int(natural.size())
                        : minimum >= room ? int(qint64(least[i]) * room / minimum)
                                          : least[i] + int(qint64(natural[i] - least[i]) * (room - minimum) / (needed - minimum));
        grid.columns[i].left = left + kPadding;
        grid.columns[i].width = width;
        left += width + 2 * kPadding;
    }
    grid.headHeight = rowHeight(grid, table.headers, 700);
    for (const auto &row : table.rows)
        grid.heights << rowHeight(grid, textsOf(row), 400);
    return grid;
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
