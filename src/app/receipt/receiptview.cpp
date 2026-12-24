#include "app/receipt/receiptview.h"

#include <QEvent>
#include <QPainter>

namespace ks {

namespace {
constexpr qreal kDots = 4.7;  // titik layar per milimeter kertas
constexpr int kShadow = 10;   // ruang untuk bayangan di sekeliling kertas
}

ReceiptView::ReceiptView(QWidget *parent) : QWidget(parent)
{
    setAccessibleName(tr("Pratinjau struk"));
}

void ReceiptView::setReceipt(const Receipt &receipt, int paperMm)
{
    m_painter.emplace(receipt, paperMm);
    setAccessibleDescription(m_painter->lines().join(u'\n')); // dibacakan pembaca layar
    setFixedSize(sizeHint());
    update();
}

QSize ReceiptView::sizeHint() const
{
    if (!m_painter)
        return {};
    return (m_painter->sizeMm() * kDots).toSize() + QSize(2 * kShadow, 2 * kShadow);
}

void ReceiptView::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        setAccessibleName(tr("Pratinjau struk"));
    QWidget::changeEvent(event);
}

void ReceiptView::paintEvent(QPaintEvent *)
{
    if (!m_painter)
        return;
    QPainter p(this);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing);
    const auto paper = rect().adjusted(kShadow, kShadow, -kShadow, -kShadow);
    p.setPen(Qt::NoPen);
    for (int i = kShadow; i > 0; --i) {
        p.setBrush(QColor(21, 51, 42, 5));
        p.drawRoundedRect(paper.adjusted(-i, 3 - i, i, i), i, i);
    }
    p.fillRect(paper, Qt::white);
    // Digambar dengan titik layar yang sebenarnya, supaya hurufnya tetap tajam di layar yang diperbesar.
    const qreal ratio = devicePixelRatioF();
    p.translate(paper.topLeft());
    p.scale(1 / ratio, 1 / ratio);
    m_painter->paint(p, kDots * ratio);
}

} // namespace ks
