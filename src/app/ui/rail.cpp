#include "app/ui/rail.h"

#include "app/ui/theme.h"

#include <QAbstractButton>
#include <QKeyEvent>
#include <QPainter>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

class RailButton : public QAbstractButton
{
public:
    RailButton(theme::Icon icon, QWidget *parent) : QAbstractButton(parent), m_icon(icon)
    {
        setCheckable(true);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(90, 62);
    }

    int badge() const { return m_badge; }
    void setBadge(int count)
    {
        m_badge = count;
        setAccessibleDescription(count > 0 ? QString::number(count) : QString());
        update();
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const QColor front = theme::color(isChecked() ? Token::Green : Token::White);
        if (isChecked() || underMouse()) {
            p.setPen(Qt::NoPen);
            p.setBrush(theme::color(isChecked() ? Token::White : Token::GreenDark));
            p.drawRoundedRect(rect(), 16, 16);
        }
        p.drawPixmap((width() - 23) / 2, 9, theme::icon(m_icon, front, 23, devicePixelRatioF()));
        p.setPen(front);
        p.setFont(theme::font(13, 600));
        p.drawText(QRect(0, 34, width(), 22), Qt::AlignCenter | Qt::TextSingleLine, text());
        if (m_badge > 0) {
            const QString number = m_badge > 99 ? u"99+"_s : QString::number(m_badge);
            p.setFont(theme::font(13, 700));
            const int w = qMax(22, p.fontMetrics().horizontalAdvance(number) + 10);
            const QRect box(width() - w - 8, 4, w, 20);
            p.setPen(Qt::NoPen);
            p.setBrush(theme::color(Token::Low));
            p.drawRoundedRect(box, 10, 10);
            p.setPen(theme::color(Token::White));
            p.drawText(box, Qt::AlignCenter, number);
        }
    }

    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
            click();
        else
            QAbstractButton::keyPressEvent(event);
    }

private:
    theme::Icon m_icon;
    int m_badge = 0;
};

// Nama pengguna di kiri bawah; diklik untuk berganti pengguna.
class RailUser : public QAbstractButton
{
public:
    explicit RailUser(QWidget *parent) : QAbstractButton(parent)
    {
        setObjectName(u"rail.user"_s);
        setCursor(Qt::PointingHandCursor);
        setFixedSize(90, 50);
    }

    QString role;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(underMouse() ? theme::color(Token::Ink) : theme::color(Token::GreenDark));
        p.drawRoundedRect(rect(), 14, 14);
        p.setPen(theme::color(Token::White));
        p.setFont(theme::font(13, 600));
        const auto name = p.fontMetrics().elidedText(text(), Qt::ElideRight, width() - 10);
        p.drawText(QRect(0, 6, width(), 19), Qt::AlignCenter | Qt::TextSingleLine, name);
        p.drawText(QRect(0, 24, width(), 19), Qt::AlignCenter | Qt::TextSingleLine, role);
    }
};

namespace {

theme::Icon iconOf(Page page)
{
    switch (page) {
    case Page::Cashier: return theme::Icon::Cart;
    case Page::History: return theme::Icon::Receipt;
    case Page::Debts: return theme::Icon::Notebook;
    case Page::Items: return theme::Icon::Box;
    case Page::Stock: return theme::Icon::Shelf;
    case Page::Reports: return theme::Icon::Chart;
    case Page::Settings: return theme::Icon::Sliders;
    case Page::Shift: return theme::Icon::Drawer;
    }
    return theme::Icon::Cart;
}

QString titleOf(Page page)
{
    switch (page) {
    case Page::Cashier: return Rail::tr("Kasir", "menu");
    case Page::History: return Rail::tr("Riwayat", "menu");
    case Page::Debts: return Rail::tr("Kasbon", "menu");
    case Page::Items: return Rail::tr("Barang", "menu");
    case Page::Stock: return Rail::tr("Stok", "menu");
    case Page::Reports: return Rail::tr("Laporan", "menu");
    case Page::Settings: return Rail::tr("Pengaturan", "menu");
    case Page::Shift: return Rail::tr("Tutup kasir", "menu");
    }
    return {};
}

} // namespace

Rail::Rail(QWidget *parent) : QWidget(parent), m_layout(new QVBoxLayout(this)), m_user(new RailUser(this))
{
    setFixedWidth(104);
    m_layout->setContentsMargins(7, 14, 7, 12);
    m_layout->setSpacing(4);
    m_layout->addStretch(1);
    m_layout->addWidget(m_user);
    connect(m_user, &QAbstractButton::clicked, this, &Rail::userClicked);
}

void Rail::setPages(const QList<Page> &pages)
{
    for (const auto &[page, button] : std::exchange(m_buttons, {}))
        delete button;
    for (const auto page : pages) {
        auto *button = new RailButton(iconOf(page), this);
        button->setObjectName(u"rail.%1"_s.arg(int(page)));
        connect(button, &QAbstractButton::clicked, this, [this, page] {
            for (const auto &[other, b] : m_buttons)
                b->setChecked(b->isChecked() && other == page); // layar yang menentukan, lewat setCurrent
            emit picked(page);
        });
        // Tutup kasir ada di bawah, di atas nama penggunanya.
        m_layout->insertWidget(page == Page::Shift ? m_layout->count() - 1 : int(m_buttons.size()), button);
        m_buttons << std::pair(page, button);
    }
    retranslate();
}

void Rail::setCurrent(Page page)
{
    for (const auto &[other, button] : m_buttons)
        button->setChecked(other == page);
}

void Rail::setBadge(Page page, int count)
{
    for (const auto &[other, button] : m_buttons) {
        if (other == page)
            button->setBadge(count);
    }
}

int Rail::badge(Page page) const
{
    for (const auto &[other, button] : m_buttons) {
        if (other == page)
            return button->badge();
    }
    return 0;
}

void Rail::setUser(const QString &name, const QString &role)
{
    m_user->setText(name);
    m_user->role = role;
    m_user->setAccessibleName(tr("Ganti pengguna, sekarang %1").arg(name));
    m_user->setToolTip(tr("Ganti pengguna"));
    m_user->update();
}

QStringList Rail::labels() const
{
    QStringList list;
    for (const auto &[page, button] : m_buttons)
        list << button->text();
    return list;
}

void Rail::retranslate()
{
    setAccessibleName(tr("Menu utama"));
    for (const auto &[page, button] : m_buttons)
        button->setText(titleOf(page));
}

void Rail::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.drawTiledPixmap(rect(), theme::blirik(devicePixelRatioF()));
}

} // namespace ks
