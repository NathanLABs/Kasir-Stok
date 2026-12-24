#include "app/screens/rack.h"

#include "app/ui/theme.h"

#include <QKeyEvent>
#include <QMouseEvent>
#include <QPainter>
#include <QScrollBar>
#include <QTextLayout>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

namespace {

constexpr int kGap = 12;
constexpr int kTop = 12;   // ruang untuk lencana jumlah yang keluar dari kotak
constexpr int kRight = 10;
constexpr int kBottom = 4;
constexpr int kNarrowest = 186;
constexpr int kShortest = 112;

// Paling banyak dua baris; sisanya diganti titik tiga. Mengembalikan tinggi yang terpakai.
int drawName(QPainter &p, const QRect &box, const QString &text)
{
    const auto font = theme::font(15, 700);
    const QFontMetrics metrics(font);
    p.setFont(font);
    QTextLayout layout(text, font);
    layout.beginLayout();
    auto first = layout.createLine();
    first.setLineWidth(box.width());
    layout.endLayout();
    const int split = first.textStart() + first.textLength();
    p.drawText(QRect(box.x(), box.y(), box.width(), metrics.height()), Qt::TextSingleLine, text.first(split).trimmed());
    if (split >= text.size())
        return metrics.height();
    p.drawText(QRect(box.x(), box.y() + metrics.height(), box.width(), metrics.height()), Qt::TextSingleLine,
               metrics.elidedText(text.sliced(split).trimmed(), Qt::ElideRight, box.width()));
    return 2 * metrics.height();
}

} // namespace

RackView::RackView(QWidget *parent) : QAbstractScrollArea(parent)
{
    setFocusPolicy(Qt::TabFocus); // klik tidak memindahkan keyboard dari kolom cari
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->setMouseTracking(true);
    viewport()->setAutoFillBackground(false);
    setAccessibleName(tr("Rak barang"));
}

int RackView::columns() const
{
    // Menurut lebar seluruhnya, bukan viewport: kalau tidak, penggulung mengurangi kolom, lalu kolom yang
    // berkurang membuat penggulung tetap diperlukan.
    return qMax(3, (width() - kRight + kGap) / (kNarrowest + kGap));
}

QSize RackView::tileSize() const
{
    const int room = viewport()->height() - kTop - kBottom;
    const int rows = qMax(1, (room + kGap) / (kShortest + kGap));
    return {(viewport()->width() - kRight - kGap * (columns() - 1)) / columns(), qMax(kShortest, (room - kGap * (rows - 1)) / rows)};
}

QRect RackView::rectAt(int index) const
{
    const auto size = tileSize();
    const int column = index % columns(), row = index / columns();
    return {QPoint(column * (size.width() + kGap), kTop + row * (size.height() + kGap) - verticalScrollBar()->value()), size};
}

QRect RackView::tileRect(qint64 itemId) const
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (m_items[i].id == itemId)
            return rectAt(i);
    }
    return {};
}

int RackView::indexAt(const QPoint &point) const
{
    for (int i = 0; i < m_items.size(); ++i) {
        if (rectAt(i).contains(point))
            return i;
    }
    return -1;
}

void RackView::setItems(const QList<Item> &items)
{
    m_items = items;
    m_hover = m_pressed = -1;
    m_current = 0;
    verticalScrollBar()->setValue(0);
    updateScrollBar();
    setAccessibleDescription(items.isEmpty() ? tr("Barang tidak ditemukan") : items.first().name);
    viewport()->update();
}

void RackView::setCartQty(const QHash<qint64, Milli> &quantities)
{
    m_inCart = quantities;
    viewport()->update();
}

void RackView::updateScrollBar()
{
    const auto size = tileSize();
    const int rows = (int(m_items.size()) + columns() - 1) / columns();
    const int content = kTop + rows * (size.height() + kGap) - kGap + kBottom;
    verticalScrollBar()->setPageStep(viewport()->height());
    verticalScrollBar()->setSingleStep(size.height() / 2);
    verticalScrollBar()->setRange(0, qMax(0, content - viewport()->height()));
}

void RackView::resizeEvent(QResizeEvent *event)
{
    QAbstractScrollArea::resizeEvent(event);
    updateScrollBar();
}

void RackView::paintEvent(QPaintEvent *)
{
    QPainter p(viewport());
    p.setRenderHint(QPainter::Antialiasing);
    if (m_items.isEmpty()) {
        const QRect box = viewport()->rect().adjusted(20, viewport()->height() / 4, -20, 0);
        p.setPen(theme::color(Token::Ink));
        p.setFont(theme::font(18, 700));
        p.drawText(box, Qt::AlignHCenter | Qt::AlignTop, tr("Barang tidak ditemukan"));
        p.setPen(theme::color(Token::Soft));
        p.setFont(theme::font(15));
        p.drawText(box.adjusted(0, 30, 0, 0), Qt::AlignHCenter | Qt::AlignTop | Qt::TextWordWrap,
                   tr("Periksa ejaannya, atau minta Pemilik menambah barang ini."));
        return;
    }
    for (int i = 0; i < m_items.size(); ++i) {
        const auto rect = rectAt(i);
        if (rect.bottom() >= -kTop && rect.top() <= viewport()->height())
            paintTile(p, rect, m_items[i], i);
    }
}

void RackView::paintTile(QPainter &p, const QRect &rect, const Item &item, int index) const
{
    const Milli inCart = m_inCart.value(item.id);
    const bool gone = item.stockQty <= 0;
    QColor border = Qt::transparent;
    if (inCart > 0)
        border = theme::color(Token::Green);
    else if (index == m_hover)
        border = QColor(21, 51, 42, 90);
    p.setPen(QPen(border, 3));
    p.setBrush(gone ? theme::color(Token::White) : theme::categoryColor(m_colors.value(item.categoryId)));
    p.drawRoundedRect(QRectF(rect).adjusted(1.5, 1.5, -1.5, -1.5), 17, 17);

    const QRect inside = rect.adjusted(16, 13, -14, -12);
    p.setPen(theme::color(Token::Ink));
    const int y = inside.top() + drawName(p, inside, item.name) + 2;
    const auto &unit = item.base();
    const QFont small = theme::font(14, 500);
    if (gone || item.isLow()) {
        const QString text = gone ? tr("Habis") : tr("Sisa %1").arg(formatQty(item.stockQty));
        const QFont bold = theme::font(14, 600);
        const QRect badge(inside.left(), y + 1, QFontMetrics(bold).horizontalAdvance(text) + 16, 22);
        p.setPen(Qt::NoPen);
        p.setBrush(theme::color(gone ? Token::Red : Token::Low));
        p.drawRoundedRect(badge, 8, 8);
        p.setPen(theme::color(Token::White));
        p.setFont(bold);
        p.drawText(badge, Qt::AlignCenter, text);
        p.setPen(theme::color(Token::Ink));
    } else {
        p.setFont(small);
        p.drawText(QRect(inside.left(), y, inside.width(), 20), Qt::TextSingleLine,
                   p.fontMetrics().elidedText(tr("Stok %1 %2").arg(formatQty(item.stockQty), unit.name), Qt::ElideRight, inside.width()));
    }

    const QString price = formatRupiah(unit.price);
    p.setFont(theme::font(17, 800));
    const int priceWidth = p.fontMetrics().horizontalAdvance(price);
    const QRect line(inside.left(), inside.bottom() - 23, inside.width(), 24);
    p.drawText(line, Qt::AlignBottom | Qt::TextSingleLine, price);
    p.setFont(theme::font(14, 600));
    const int room = inside.width() - priceWidth - 5;
    p.drawText(line.adjusted(priceWidth + 5, 0, 0, -1), Qt::AlignBottom | Qt::TextSingleLine,
               p.fontMetrics().elidedText(tr("per %1").arg(unit.name), Qt::ElideRight, room));

    if (inCart > 0) {
        const QString number = formatQty(inCart);
        const QFont bold = theme::font(15, 700);
        const int width = qMax(28, QFontMetrics(bold).horizontalAdvance(number) + 14);
        const QRect badge(rect.right() - width + 9, rect.top() - 11, width, 28);
        p.setPen(QPen(theme::color(Token::Background), 2));
        p.setBrush(theme::color(Token::Green));
        p.drawRoundedRect(badge, 14, 14);
        p.setPen(theme::color(Token::White));
        p.setFont(bold);
        p.drawText(badge, Qt::AlignCenter, number);
    }
    if (hasFocus() && index == m_current) {
        p.setPen(QPen(theme::color(Token::Focus), 3));
        p.setBrush(Qt::NoBrush);
        p.drawRoundedRect(QRectF(rect).adjusted(1.5, 1.5, -1.5, -1.5), 17, 17);
    }
}

void RackView::mouseMoveEvent(QMouseEvent *event)
{
    const int index = indexAt(event->position().toPoint());
    if (index != m_hover) {
        m_hover = index;
        viewport()->setCursor(index >= 0 ? Qt::PointingHandCursor : Qt::ArrowCursor);
        viewport()->update();
    }
}

void RackView::leaveEvent(QEvent *)
{
    m_hover = -1;
    viewport()->update();
}

void RackView::mousePressEvent(QMouseEvent *event)
{
    if (event->button() == Qt::LeftButton)
        m_pressed = indexAt(event->position().toPoint());
}

void RackView::mouseDoubleClickEvent(QMouseEvent *event)
{
    mousePressEvent(event); // klik cepat dua kali berarti dua barang
}

void RackView::mouseReleaseEvent(QMouseEvent *event)
{
    const int index = indexAt(event->position().toPoint());
    if (event->button() == Qt::LeftButton && index >= 0 && index == std::exchange(m_pressed, -1))
        emit picked(m_items[index].id);
}

void RackView::setCurrent(int index)
{
    if (m_items.isEmpty())
        return;
    m_current = qBound(0, index, int(m_items.size()) - 1);
    const auto rect = rectAt(m_current);
    if (rect.top() < kTop)
        verticalScrollBar()->setValue(verticalScrollBar()->value() + rect.top() - kTop);
    else if (rect.bottom() > viewport()->height() - kBottom)
        verticalScrollBar()->setValue(verticalScrollBar()->value() + rect.bottom() - viewport()->height() + kBottom);
    setAccessibleDescription(m_items[m_current].name);
    viewport()->update();
}

void RackView::keyPressEvent(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Left: setCurrent(m_current - 1); break;
    case Qt::Key_Right: setCurrent(m_current + 1); break;
    case Qt::Key_Up: setCurrent(m_current >= columns() ? m_current - columns() : m_current); break;
    case Qt::Key_Down: setCurrent(m_current + columns() < m_items.size() ? m_current + columns() : m_current); break;
    case Qt::Key_Home: setCurrent(0); break;
    case Qt::Key_End: setCurrent(int(m_items.size()) - 1); break;
    case Qt::Key_Return:
    case Qt::Key_Enter:
    case Qt::Key_Space:
        if (!m_items.isEmpty() && !event->isAutoRepeat())
            emit picked(m_items[m_current].id);
        break;
    default: QAbstractScrollArea::keyPressEvent(event);
    }
}

void RackView::focusInEvent(QFocusEvent *event)
{
    QAbstractScrollArea::focusInEvent(event);
    viewport()->update();
}

void RackView::focusOutEvent(QFocusEvent *event)
{
    QAbstractScrollArea::focusOutEvent(event);
    viewport()->update();
}

void RackView::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange) {
        setAccessibleName(tr("Rak barang"));
        viewport()->update();
    }
    QAbstractScrollArea::changeEvent(event);
}

} // namespace ks
