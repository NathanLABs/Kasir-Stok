#include "app/charts/methodbar.h"

#include "app/ui/theme.h"

#include <QPainter>
#include <QPainterPath>

namespace ks {

using theme::Token;

MethodBar::MethodBar(QWidget *parent) : QWidget(parent)
{
    setFixedHeight(10);
}

QColor MethodBar::colorOf(PayMethod method)
{
    switch (method) {
    case PayMethod::Cash: return theme::color(Token::PayCash);
    case PayMethod::Qris: return theme::color(Token::PayQris);
    case PayMethod::Transfer: return theme::color(Token::PayTransfer);
    case PayMethod::Debt: return theme::color(Token::PayDebt);
    }
    return {};
}

void MethodBar::setAmounts(const std::array<Rupiah, 4> &amounts)
{
    m_amounts = amounts;
    update();
}

void MethodBar::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    QPainterPath shape;
    shape.addRoundedRect(rect(), 4, 4);
    p.setClipPath(shape);
    p.fillRect(rect(), theme::color(Token::Line));
    Rupiah total = 0;
    int parts = 0;
    for (const auto amount : m_amounts) {
        total += qMax<Rupiah>(0, amount);
        parts += amount > 0;
    }
    if (total == 0)
        return;
    p.fillRect(rect(), theme::color(Token::White));
    const int room = width() - 2 * (parts - 1);
    Rupiah before = 0;
    int gaps = 0;
    for (size_t i = 0; i < m_amounts.size(); ++i) {
        if (m_amounts[i] <= 0)
            continue;
        const int left = int(room * before / total) + 2 * gaps;
        before += m_amounts[i];
        const int right = int(room * before / total) + 2 * gaps;
        p.fillRect(QRect(left, 0, qMax(2, right - left), height()), colorOf(PayMethod(i)));
        ++gaps;
    }
}

} // namespace ks
