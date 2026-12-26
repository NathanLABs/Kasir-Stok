#include "app/ui/dialog.h"

#include "app/ui/theme.h"

#include <QApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QVBoxLayout>

#include <windows.h>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kWidth = 470;
constexpr int kShadow = 26;

class Scrim : public QWidget
{
public:
    explicit Scrim(QWidget *window) : QWidget(window)
    {
        setGeometry(window->rect());
        window->installEventFilter(this);
        show();
        raise();
    }

protected:
    void paintEvent(QPaintEvent *) override { QPainter(this).fillRect(rect(), QColor(14, 36, 29, 140)); }
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::Resize)
            setGeometry(parentWidget()->rect());
        return QWidget::eventFilter(object, event);
    }
};

// kursor bantu dari Qt tampak sebagai titik hitam di jendela transparan.
// di layar sentuh dibiarkan, karena papan ketiknya bergantung pada kursor itu
void hideHelperCaret(WId window)
{
    static const bool touch = GetSystemMetrics(SM_MAXIMUMTOUCHES) > 0;
    GUITHREADINFO info{};
    info.cbSize = sizeof info;
    if (!touch && GetGUIThreadInfo(GetCurrentThreadId(), &info) && (info.flags & GUI_CARETBLINKING) && info.hwndCaret == HWND(window))
        HideCaret(info.hwndCaret);
}

} // namespace

Dialog::Dialog(QWidget *parent, const QString &title)
    : QDialog(parent, Qt::Dialog | Qt::FramelessWindowHint), m_title(makeLabel({}, nullptr, this)), m_error(makeLabel({}, "error", this))
{
    setAttribute(Qt::WA_TranslucentBackground);
    setFixedWidth(kWidth + 2 * kShadow);

    auto *outer = new QVBoxLayout(this);
    outer->setContentsMargins(kShadow + 26, kShadow + 24, kShadow + 26, kShadow + 22);
    outer->setSpacing(14);
    m_title->setStyleSheet(u"font-size: 22px; font-weight: 800"_s);
    m_title->setWordWrap(true);
    setTitle(title);
    outer->addWidget(m_title);
    m_content = new QVBoxLayout;
    m_content->setSpacing(12);
    outer->addLayout(m_content);
    m_error->setWordWrap(true);
    m_error->setObjectName(u"dialog.error"_s);
    m_error->hide();
    outer->addWidget(m_error);
    m_actions = new QHBoxLayout;
    m_actions->setSpacing(10);
    outer->addLayout(m_actions);

    m_back = new Button(tr("Kembali"), this);
    m_back->setObjectName(u"dialog.back"_s);
    m_back->setFixedHeight(50);
    connect(m_back, &QPushButton::clicked, this, &QDialog::reject);
    m_actions->addWidget(m_back);
}

Dialog::~Dialog()
{
    delete m_scrim;
}

void Dialog::setTitle(const QString &title)
{
    m_title->setText(title);
    setWindowTitle(title);
    setAccessibleName(title);
}

void Dialog::setContentWidth(int width)
{
    setFixedWidth(width + 2 * kShadow);
}

void Dialog::addText(const QString &text)
{
    auto *label = makeLabel(text, nullptr, this);
    label->setWordWrap(true);
    m_content->addWidget(label);
}

void Dialog::addWidget(QWidget *widget)
{
    m_content->addWidget(widget);
}

void Dialog::addLayout(QLayout *layout)
{
    m_content->addLayout(layout);
}

Button *Dialog::addAction(const QString &label, Button::Kind kind)
{
    m_action = new Button(label, this, kind);
    m_risky = m_risky || kind == Button::Kind::DangerFill;
    m_action->setObjectName(u"dialog.action"_s);
    m_action->setFixedHeight(50);
    m_action->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    connect(m_action, &QPushButton::clicked, this, &Dialog::trySubmit);
    m_actions->insertWidget(0, m_action, 1);
    setTabOrder(m_action, m_back);
    return m_action;
}

Button *Dialog::addChoice(const QString &label, Button::Kind kind)
{
    auto *button = new Button(label, this, kind);
    button->setFixedHeight(50);
    m_actions->insertWidget(m_actions->count() - 1, button);
    setTabOrder(button, m_back);
    return button;
}

void Dialog::setError(const QString &text)
{
    m_error->setText(text);
    m_error->setVisible(!text.isEmpty());
}

QString Dialog::error() const
{
    return m_error->text();
}

void Dialog::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    const QRectF box = QRectF(rect()).adjusted(kShadow, kShadow, -kShadow, -kShadow);
    for (int i = kShadow - 4; i > 0; i -= 3) {
        p.setBrush(QColor(10, 30, 22, 7));
        p.drawRoundedRect(box.adjusted(-i, -i + 4, i, i), 26 + i, 26 + i);
    }
    p.setBrush(theme::color(theme::Token::White));
    p.drawRoundedRect(box, 26, 26);
}

void Dialog::done(int result)
{
    QDialog::done(result);
    if (auto *window = parentWidget() ? parentWidget()->window() : nullptr) {
        window->activateWindow();
        if (m_opener && m_opener->isVisible() && m_opener->isEnabled())
            m_opener->setFocus();
    }
}

void Dialog::showEvent(QShowEvent *event)
{
    if (!m_opener)
        m_opener = QApplication::focusWidget();
    if (auto *window = parentWidget() ? parentWidget()->window() : nullptr) {
        if (!m_scrim)
            m_scrim = new Scrim(window);
    }
    if (m_action && m_action->isEnabled() && (!focusWidget() || focusWidget() == m_back))
        (m_risky ? m_back : m_action)->setFocus();
    fit();
    QDialog::showEvent(event);
}

void Dialog::fit()
{
    layout()->activate();
    resize(width(), layout()->totalHeightForWidth(width()));
    if (const auto *window = parentWidget() ? parentWidget()->window() : nullptr)
        move(window->mapToGlobal(window->rect().center()) - rect().center());
}

bool Dialog::event(QEvent *event)
{
    const bool handled = QDialog::event(event);
    if (event->type() == QEvent::LayoutRequest && isVisible())
        fit();
    if (event->type() == QEvent::UpdateRequest)
        hideHelperCaret(internalWinId());
    return handled;
}

void Dialog::hideEvent(QHideEvent *event)
{
    delete m_scrim;
    QDialog::hideEvent(event);
}

void Dialog::trySubmit()
{
    if (isVisible()) // Enter kedua bisa datang terlambat, jangan menyimpan dua kali
        submit();
}

void Dialog::keyPressEvent(QKeyEvent *event)
{
    if ((event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) && m_action) {
        // tindakan berbahaya tidak dijalankan hanya karena Enter
        const bool meant = !m_risky || qobject_cast<QLineEdit *>(focusWidget());
        if (meant && m_action->isEnabled() && !event->isAutoRepeat())
            trySubmit();
        return;
    }
    QDialog::keyPressEvent(event);
}

} // namespace ks
