#include "app/receipt/paperpainter.h"

#include "app/ui/theme.h"

#include <QFontMetricsF>
#include <QPainter>
#include <QTextLayout>

#include <array>
#include <numeric>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr qreal kUnits = 40; // 1/40 mm
constexpr qreal kLine = 1.36;
constexpr qreal kSafety = 0.97;
constexpr qreal kTop = 3;
constexpr qreal kBottom = 5;
constexpr qreal kGap = 1.7;

QFont designFont(int size, int weight)
{
    auto font = theme::font(size, weight);
    font.setHintingPreference(QFont::PreferNoHinting);
    return font;
}

constexpr int kInk = 245;

QImage trimmed(const QImage &logo)
{
    QImage page(logo.size(), QImage::Format_RGB32);
    page.fill(Qt::white);
    QPainter(&page).drawImage(0, 0, logo);
    const auto gray = page.convertToFormat(QImage::Format_Grayscale8);
    QRect ink;
    for (int y = 0; y < gray.height(); ++y) {
        const auto *line = gray.constScanLine(y), *end = line + gray.width();
        const auto isInk = [](uchar c) { return c < kInk; };
        const auto *first = std::find_if(line, end, isInk);
        if (first == end)
            continue;
        const auto *last = std::find_if(std::reverse_iterator(end), std::reverse_iterator(line), isInk).base() - 1;
        ink |= QRect(QPoint(int(first - line), y), QPoint(int(last - line), y));
    }
    return ink.isEmpty() ? QImage() : page.copy(ink);
}

// yang paling gelap dibuat hitam penuh, biar logonya gak bintik-bintik
QImage blackAndWhite(const QImage &logo, const QSize &size)
{
    auto gray = logo.scaled(size, Qt::IgnoreAspectRatio, Qt::SmoothTransformation).convertToFormat(QImage::Format_Grayscale8);
    std::array<int, 256> histogram{};
    for (int y = 0; y < gray.height(); ++y) {
        const auto *line = gray.constScanLine(y);
        for (int x = 0; x < gray.width(); ++x)
            ++histogram[line[x]];
    }
    const int inked = std::accumulate(histogram.begin(), histogram.begin() + kInk, 0);
    int black = 0;
    for (int seen = 0; black < kInk - 1; ++black) {
        seen += histogram[size_t(black)];
        if (seen * 5 >= inked)
            break;
    }
    for (int y = 0; y < gray.height(); ++y) {
        auto *line = gray.scanLine(y);
        for (int x = 0; x < gray.width(); ++x)
            line[x] = uchar(qMax(0, line[x] - black) * 255 / (255 - black));
    }
    return gray.convertToFormat(QImage::Format_Mono, Qt::DiffuseDither).convertToFormat(QImage::Format_RGB32);
}

} // namespace

PaperPainter::PaperPainter(const QString &title, int paperMm)
    : m_paperMm(paperMm), m_left((paperMm - printableMm(paperMm)) / 2.0), m_width(printableMm(paperMm)), m_height(kTop), m_title(title)
{
}

void PaperPainter::finish()
{
    m_height += kBottom;
}

QStringList PaperPainter::lines() const
{
    QStringList all;
    for (const auto &t : m_texts)
        all << t.text;
    return all;
}

qreal PaperPainter::lineHeight(const Style &style)
{
    return style.size / kUnits * kLine;
}

qreal PaperPainter::widthOf(const QString &text, const Style &style)
{
    return QFontMetricsF(designFont(style.size, style.weight)).horizontalAdvance(text) / kUnits / kSafety;
}

QStringList PaperPainter::wrap(const QString &text, const Style &style, qreal width)
{
    QStringList lines;
    QTextOption option;
    option.setWrapMode(QTextOption::WrapAtWordBoundaryOrAnywhere);
    QTextLayout layout(text.simplified(), designFont(style.size, style.weight));
    layout.setTextOption(option);
    layout.beginLayout();
    for (auto line = layout.createLine(); line.isValid(); line = layout.createLine()) {
        line.setLineWidth(width * kUnits * kSafety);
        lines << layout.text().sliced(line.textStart(), line.textLength()).trimmed();
    }
    layout.endLayout();
    return lines;
}

PaperPainter::Style PaperPainter::shrinkToFit(const QString &text, Style style, qreal width)
{
    while (style.size > 60 && widthOf(text, style) > width)
        style.size -= 4;
    return style;
}

void PaperPainter::addLine(const QRectF &box, const QString &text, const Style &style, Qt::Alignment align, bool white)
{
    if (!text.isEmpty())
        m_texts << Text{box, text, style, align, white};
}

void PaperPainter::centered(const QString &text, const Style &style)
{
    if (text.simplified().isEmpty())
        return;
    for (const auto &line : wrap(text, style, m_width)) {
        addLine({m_left, m_height, m_width, lineHeight(style)}, line, style, Qt::AlignHCenter);
        m_height += lineHeight(style);
    }
}

void PaperPainter::pair(const QString &left, const QString &right, const Style &style)
{
    const auto rightStyle = shrinkToFit(right, style, m_width);
    const qreal rightWidth = right.isEmpty() ? 0 : widthOf(right, rightStyle) + kColumnGap;
    const qreal room = m_width - rightWidth;
    const bool together = widthOf(left, style) <= room || room >= m_width * 0.35;
    const auto lines = wrap(left, style, together ? room : m_width);
    const qreal height = lineHeight(style);
    for (const auto &line : lines) {
        addLine({m_left, m_height, together ? room : m_width, height}, line, style, Qt::AlignLeft);
        m_height += height;
    }
    if (right.isEmpty())
        return;
    if (!together)
        m_height += height;
    addLine({m_left, m_height - height, m_width, height}, right, rightStyle, Qt::AlignRight);
}

void PaperPainter::rule()
{
    m_height += kGap;
    m_rules << m_height;
    m_height += kGap;
}

void PaperPainter::stamp(const QString &text)
{
    const Style style{kNormal.size, 700};
    constexpr qreal inside = 1.1;
    m_height += kGap;
    const auto lines = wrap(text, style, m_width - 2 * inside);
    m_blocks << QRectF(m_left, m_height, m_width, lines.size() * lineHeight(style) + 2 * inside);
    m_height += inside;
    for (const auto &line : lines) {
        addLine({m_left + inside, m_height, m_width - 2 * inside, lineHeight(style)}, line, style, Qt::AlignHCenter, true);
        m_height += lineHeight(style);
    }
    m_height += inside + kGap;
}

void PaperPainter::logo(const QByteArray &image)
{
    if (const auto picture = QImage::fromData(image); !picture.isNull())
        m_logo = trimmed(picture);
    if (m_logo.isNull())
        return;
    const auto size = QSizeF(m_logo.size()).scaled(m_width * 0.6, 16, Qt::KeepAspectRatio);
    m_logoBox = QRectF(m_left + (m_width - size.width()) / 2, m_height, size.width(), size.height());
    m_height += size.height() + 1.5;
}

void PaperPainter::paint(QPainter &p, qreal dots) const
{
    const bool smooth = p.testRenderHint(QPainter::TextAntialiasing);
    const auto at = [dots](qreal mm) { return qRound(mm * dots); };
    const auto area = [&](const QRectF &r) { return QRect(at(r.left()), at(r.top()), at(r.right()) - at(r.left()), at(r.bottom()) - at(r.top())); };

    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(Qt::black);
    if (!m_logo.isNull()) {
        const auto box = area(m_logoBox);
        p.drawImage(box.topLeft(), blackAndWhite(m_logo, box.size()));
    }
    for (const auto &block : m_blocks)
        p.drawRoundedRect(area(block), 1.2 * dots, 1.2 * dots);
    const int thick = qMax(1, at(0.3));
    for (const qreal y : m_rules) {
        for (qreal x = m_left; x < m_left + m_width - 0.1; x += 1.4)
            p.fillRect(QRect(at(x), at(y) - thick / 2, at(qMin(x + 0.85, m_left + m_width)) - at(x), thick), Qt::black);
    }
    for (const auto &t : m_texts) {
        auto font = theme::font(qMax(1, at(t.style.size / kUnits)), t.style.weight);
        if (!smooth)
            font.setStyleStrategy(QFont::NoAntialias);
        p.setFont(font);
        p.setPen(t.white ? Qt::white : Qt::black);
        p.drawText(area(t.box), t.align | Qt::AlignVCenter | Qt::TextSingleLine | Qt::TextDontClip, t.text);
    }
    p.restore();
}

} // namespace ks
