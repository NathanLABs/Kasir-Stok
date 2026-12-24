#include "app/ui/enamelpanel.h"

#include "app/ui/theme.h"

#include <QPainter>

namespace ks {

using theme::Token;

EnamelPanel::EnamelPanel(QWidget *parent) : QWidget(parent) {}

void EnamelPanel::setTitle(const QString &title, const QString &below)
{
    m_title = title;
    m_below = below;
    setAccessibleName(title);
    update();
}

void EnamelPanel::setCredit(const QString &text)
{
    m_credit = text;
    setAccessibleDescription(text);
    update();
}

void EnamelPanel::setSteps(const QStringList &steps, int current)
{
    m_steps = steps;
    m_current = current;
    update();
}

void EnamelPanel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.drawTiledPixmap(rect(), theme::blirik(devicePixelRatioF()));
    const int margin = m_steps.isEmpty() ? 64 : 36;
    const QRect area = rect().adjusted(margin, margin, -margin, -margin);

    // Tulisan duduk di atas hijau polos, supaya bintiknya tidak mengganggu.
    const auto write = [&](const QRect &box, const QFont &font, const QString &text, int flags) {
        p.setFont(font);
        const QRect used = p.boundingRect(box, flags, text);
        p.setPen(Qt::NoPen);
        p.setBrush(theme::color(Token::Green));
        p.drawRoundedRect(used.adjusted(-10, -5, 10, 5), 12, 12);
        p.setPen(theme::color(Token::White));
        p.drawText(box, flags, text);
        return used;
    };

    if (!m_credit.isEmpty())
        write(area, theme::font(15, 500), m_credit, Qt::AlignLeft | Qt::TextWordWrap | (m_steps.isEmpty() ? Qt::AlignTop : Qt::AlignBottom));
    if (m_steps.isEmpty()) {
        const int flags = Qt::AlignLeft | Qt::AlignBottom | Qt::TextWordWrap;
        const QRect below = write(area, theme::font(17, 500), m_below, flags);
        write(area.adjusted(0, 0, 0, -(below.height() + 20)), theme::font(60, 800), m_title, flags);
        return;
    }
    write(area, theme::font(26, 800), m_title, Qt::AlignLeft | Qt::AlignTop);
    int y = area.top() + 72;
    for (int i = 0; i < m_steps.size(); ++i, y += 46) {
        const bool now = i == m_current, done = i < m_current;
        const QRect dot(area.left(), y, 30, 30);
        p.setPen(QPen(theme::color(Token::White), 2));
        p.setBrush(now || done ? theme::color(Token::White) : theme::color(Token::Green));
        p.drawEllipse(dot);
        p.setPen(theme::color(now || done ? Token::Green : Token::White));
        p.setFont(theme::font(14, 700));
        p.drawText(dot, Qt::AlignCenter, QString::number(i + 1));
        write(QRect(dot.right() + 16, y, area.width() - 46, 30), theme::font(16, now ? 700 : 500), m_steps[i],
              Qt::AlignLeft | Qt::AlignVCenter | Qt::TextSingleLine);
    }
}

} // namespace ks
