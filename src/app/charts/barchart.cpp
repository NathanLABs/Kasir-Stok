#include "app/charts/barchart.h"

#include "app/language.h"
#include "app/ui/theme.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

namespace {

constexpr int kBar = 24;
constexpr int kRound = 4;
constexpr int kTop = 26;
constexpr int kBottom = 30;
constexpr int kMostTicks = 4;

QFont small(int weight = 400)
{
    return theme::font(14, weight);
}

} // namespace

BarChart::BarChart(QWidget *parent) : QWidget(parent)
{
    setMouseTracking(true);
    setFocusPolicy(Qt::StrongFocus);
}

QList<Rupiah> BarChart::ticks(Rupiah lowest, Rupiah highest)
{
    const Rupiah span = highest - lowest;
    if (span <= 0)
        return {0};
    Rupiah step = 1;
    for (int i = 0; span / step > kMostTicks || (span / step == kMostTicks && span % step); ++i)
        step = i % 3 == 1 ? step / 2 * 5 : step * 2; // 1, 2, 5, 10, 20, 50, ...
    QList<Rupiah> list;
    for (Rupiah value = lowest < 0 ? -((-lowest + step - 1) / step) * step : 0; value <= highest; value += step)
        list << value;
    return list;
}

void BarChart::setBars(const QList<Bar> &bars)
{
    m_bars = bars;
    Rupiah lowest = 0, highest = 0;
    for (const auto &bar : bars) {
        lowest = qMin(lowest, bar.value);
        highest = qMax(highest, bar.value);
    }
    m_ticks = ticks(lowest, highest);
    m_low = m_ticks.first();
    m_high = qMax(highest, m_ticks.last());
    if (m_high == m_low)
        m_high = m_low + 1;
    m_highlight = -1;
    setAccessibleDescription({});
    update();
}

QRect BarChart::area() const
{
    int labels = 0;
    const QFontMetrics metrics(small());
    for (const auto tick : m_ticks)
        labels = qMax(labels, metrics.horizontalAdvance(uiShortMoney(tick)));
    return rect().adjusted(labels + 12, kTop, 0, -kBottom);
}

int BarChart::yOf(Rupiah value) const
{
    const auto box = area();
    return box.bottom() - int((value - m_low) * box.height() / (m_high - m_low));
}

QRect BarChart::slot(int index) const
{
    const auto box = area();
    const int count = int(m_bars.size());
    const int left = box.left() + box.width() * index / count, right = box.left() + box.width() * (index + 1) / count;
    return {left, box.top(), right - left, box.height()};
}

QRect BarChart::barRect(int index) const
{
    const auto place = slot(index);
    const int width = qBound(3, place.width() * 6 / 10, kBar);
    const int zero = yOf(0), end = yOf(m_bars[index].value);
    return {place.center().x() - width / 2, qMin(zero, end), width, qAbs(zero - end)};
}

void BarChart::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const auto box = area();
    p.setFont(small());
    for (const auto tick : m_ticks) {
        const int y = yOf(tick);
        p.fillRect(QRect(box.left(), y, box.width(), 1), theme::color(tick == 0 ? Token::Border : Token::Line));
        p.setPen(theme::color(Token::Soft));
        p.drawText(QRect(0, y - 10, box.left() - 10, 20), Qt::AlignRight | Qt::AlignVCenter, uiShortMoney(tick));
    }
    for (int i = 0; i < m_bars.size(); ++i) {
        const auto bar = barRect(i);
        if (bar.height() == 0)
            continue;
        const int round = qMin(kRound, qMin(bar.width(), bar.height()) / 2);
        const QRectF shape(bar);
        QPainterPath path;
        path.addRoundedRect(shape, round, round);
        path.addRect(m_bars[i].value > 0 ? shape.adjusted(0, round, 0, 0) : shape.adjusted(0, 0, 0, -round));
        path.setFillRule(Qt::WindingFill);
        p.fillPath(path, theme::color(i == m_highlight ? Token::GreenDark : Token::PayCash));
    }
    paintLabels(p);
    if (m_highlight >= 0)
        paintTip(p);
}

void BarChart::paintLabels(QPainter &p) const
{
    const int last = int(m_bars.size()) - 1;
    if (last < 0)
        return;
    const QFontMetrics plain(small()), strong(small(700));
    int widest = 0;
    for (const auto &bar : m_bars)
        widest = qMax(widest, plain.horizontalAdvance(bar.label));
    const int each = qMax(1, qCeil(qreal(widest + 10) * m_bars.size() / qMax(1, area().width())));
    p.setFont(small());
    p.setPen(theme::color(Token::Soft));
    for (int i = last; i >= 0; i -= each) {
        const int width = plain.horizontalAdvance(m_bars[i].label);
        const int left = qBound(0, slot(i).center().x() - width / 2, this->width() - width);
        p.drawText(QRect(left, height() - 22, width + 2, 20), Qt::AlignLeft | Qt::AlignVCenter, m_bars[i].label);
    }

    const auto most = std::max_element(m_bars.begin(), m_bars.end(), [](const Bar &a, const Bar &b) { return a.value < b.value; }) - m_bars.begin();
    p.setFont(small(700));
    p.setPen(theme::color(Token::Ink));
    QRect used;
    for (const int i : {int(most), last}) {
        const auto value = m_bars[i].value;
        const auto text = formatRupiah(value);
        const int width = strong.horizontalAdvance(text) + 2;
        const auto bar = barRect(i);
        const int left = qBound(0, bar.center().x() - width / 2, this->width() - width);
        const QRect place(left, value < 0 ? bar.bottom() + 3 : bar.top() - 23, width, 20);
        bool crowded = place.adjusted(-6, 0, 6, 0).intersects(used);
        for (int other = 0; other < m_bars.size() && !crowded; ++other)
            crowded = other != i && barRect(other).intersects(place);
        if (value == 0 || crowded)
            continue;
        p.drawText(place, Qt::AlignCenter, text);
        used = place;
    }
}

void BarChart::paintTip(QPainter &p) const
{
    const auto &bar = m_bars[m_highlight];
    const auto money = formatRupiah(bar.value, true);
    const auto big = theme::font(17, 700);
    const int width = qMax(QFontMetrics(big).horizontalAdvance(money),
                           qMax(QFontMetrics(small()).horizontalAdvance(bar.fullLabel), QFontMetrics(small()).horizontalAdvance(bar.note))) + 26;
    const int tall = 72;
    const auto shape = barRect(m_highlight);
    int left = shape.right() + 8;
    if (left + width > this->width())
        left = shape.left() - 8 - width;
    const QRect box(qMax(0, left), qBound(0, shape.top() - 10, qMax(0, height() - tall)), width, tall);
    p.setPen(Qt::NoPen);
    p.setBrush(theme::color(Token::Ink));
    p.drawRoundedRect(box, 12, 12);
    p.setPen(theme::color(Token::White));
    p.setFont(big);
    p.drawText(box.adjusted(13, 7, 0, 0), Qt::AlignLeft | Qt::AlignTop, money);
    p.setFont(small());
    p.drawText(box.adjusted(13, 29, 0, 0), Qt::AlignLeft | Qt::AlignTop, bar.fullLabel);
    p.drawText(box.adjusted(13, 47, 0, 0), Qt::AlignLeft | Qt::AlignTop, bar.note);
}

void BarChart::highlight(int index)
{
    if (index == m_highlight)
        return;
    m_highlight = index;
    const auto text = index < 0 ? QString() : m_bars[index].fullLabel + u", "_s + formatRupiah(m_bars[index].value, true) + u", "_s + m_bars[index].note;
    setAccessibleDescription(text);
    update();
}

void BarChart::mouseMoveEvent(QMouseEvent *event)
{
    for (int i = 0; i < m_bars.size(); ++i) {
        const auto place = slot(i);
        if (event->pos().x() >= place.left() && event->pos().x() <= place.right())
            return highlight(i);
    }
    highlight(-1);
}

void BarChart::leaveEvent(QEvent *event)
{
    highlight(-1);
    QWidget::leaveEvent(event);
}

void BarChart::keyPressEvent(QKeyEvent *event)
{
    const int last = int(m_bars.size()) - 1;
    const int now = m_highlight < 0 ? last : m_highlight;
    switch (event->key()) {
    case Qt::Key_Left: return highlight(qMax(qMin(0, last), now - 1));
    case Qt::Key_Right: return highlight(qMin(last, now + 1));
    case Qt::Key_Home: return highlight(qMin(0, last));
    case Qt::Key_End: return highlight(last);
    default: QWidget::keyPressEvent(event);
    }
}

void BarChart::focusInEvent(QFocusEvent *event)
{
    if (event->reason() != Qt::MouseFocusReason)
        highlight(int(m_bars.size()) - 1);
    QWidget::focusInEvent(event);
}

void BarChart::focusOutEvent(QFocusEvent *event)
{
    highlight(-1);
    QWidget::focusOutEvent(event);
}

} // namespace ks
