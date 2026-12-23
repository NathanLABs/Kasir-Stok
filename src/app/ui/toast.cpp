#include "app/ui/toast.h"

#include "app/ui/theme.h"

#include <QAccessible>
#include <QDialog>
#include <QEvent>
#include <QLabel>
#include <QPainter>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class Toast : public QLabel
{
public:
    explicit Toast(QWidget *window) : QLabel(window)
    {
        setObjectName(u"toast"_s);
        setTextFormat(Qt::PlainText);
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFont(theme::font(15, 600));
        setContentsMargins(20, 12, 20, 12);
        setAlignment(Qt::AlignCenter);
        QPalette p = palette();
        p.setColor(QPalette::WindowText, theme::color(theme::Token::White));
        setPalette(p);
        setStyleSheet(u"color: white"_s);
        window->installEventFilter(this);
        m_timer.setSingleShot(true);
        connect(&m_timer, &QTimer::timeout, this, &QWidget::hide);
    }

    void present(const QString &text)
    {
        setText(text);
        setWordWrap(false);
        if (sizeHint().width() > 640) {
            setWordWrap(true);
            setFixedWidth(640);
        } else {
            setMinimumWidth(0);
            setMaximumWidth(QWIDGETSIZE_MAX);
        }
        adjustSize();
        place();
        show();
        raise();
        m_timer.start(3400);
        QAccessibleEvent event(this, QAccessible::Alert); // dibacakan pembaca layar
        QAccessible::updateAccessibility(&event);
    }

protected:
    void paintEvent(QPaintEvent *event) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(theme::color(theme::Token::Ink));
        p.drawRoundedRect(rect(), 14, 14);
        p.end();
        QLabel::paintEvent(event);
    }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::Resize)
            place();
        return QLabel::eventFilter(object, event);
    }

private:
    void place() { move((parentWidget()->width() - width()) / 2, parentWidget()->height() - height() - 22); }

    QTimer m_timer;
};

} // namespace

void toast(QWidget *anywhere, const QString &text)
{
    auto *window = anywhere->window();
    while (qobject_cast<QDialog *>(window) && window->parentWidget())
        window = window->parentWidget()->window();
    auto *label = window->findChild<QLabel *>(u"toast"_s, Qt::FindDirectChildrenOnly);
    if (!label)
        label = new Toast(window);
    static_cast<Toast *>(label)->present(text);
}

} // namespace ks
