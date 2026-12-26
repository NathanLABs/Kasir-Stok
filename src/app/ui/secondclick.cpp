#include "app/ui/secondclick.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QPointer>
#include <QWidget>
#include <QWindow>

namespace ks {

namespace {

// ditangkap di jendela, sebelum sampai ke tombolnya
class SecondClick : public QObject
{
public:
    explicit SecondClick(QObject *parent) : QObject(parent) { qApp->installEventFilter(this); }

    void arm(bool briefly)
    {
        if (!m_working && !recent())
            return;
        m_replaced = true;
        m_briefly = briefly;
    }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        switch (event->type()) {
        case QEvent::KeyPress:
        case QEvent::Wheel:
            forget();
            return false;
        case QEvent::MouseButtonPress:
        case QEvent::MouseButtonDblClick:
            if (!object->isWindowType())
                return false;
            m_ignoring = !counts(object, static_cast<QMouseEvent *>(event)->globalPosition().toPoint());
            return m_ignoring;
        case QEvent::MouseButtonRelease:
            if (!object->isWindowType())
                return false;
            // dihitung dari selesainya klik pertama
            if (!m_ignoring)
                QMetaObject::invokeMethod(this, [this] { settle(); }, Qt::QueuedConnection);
            return m_ignoring;
        default:
            return false;
        }
    }

private:
    bool counts(const QObject *window, const QPoint &where)
    {
        auto *top = QApplication::activePopupWidget();
        if (top && !top->geometry().contains(where)) {
            forget();
            return true;
        }
        if (!top) {
            for (auto *widget : QApplication::topLevelWidgets()) {
                if (widget->windowHandle() == window)
                    top = widget;
            }
        }
        QWidget *target = top ? top->childAt(top->mapFromGlobal(where)) : nullptr;
        if (!target)
            target = top;
        const bool again = recent() && (where - m_where).manhattanLength() < 2 * QApplication::startDragDistance();
        if (again && (m_replaced || target != m_target)) {
            if (target != m_target || !m_briefly)
                m_since.start();
            return false;
        }
        m_target = target;
        m_where = where;
        m_replaced = false;
        m_briefly = false;
        m_working = true;
        m_since.start();
        return true;
    }

    void settle()
    {
        if (m_working)
            m_since.start();
        m_working = false;
    }

    void forget()
    {
        m_working = false;
        m_since.invalidate();
    }

    bool recent() const
    {
        const int pause = QApplication::doubleClickInterval();
        return pause > 0 && m_since.isValid() && !m_since.hasExpired(pause);
    }

    QPointer<QWidget> m_target;
    QPoint m_where;
    QElapsedTimer m_since;
    bool m_working = false;
    bool m_replaced = false;
    bool m_briefly = false;
    bool m_ignoring = false;
};

SecondClick *instance()
{
    static QPointer<SecondClick> guard;
    if (!guard)
        guard = new SecondClick(qApp);
    return guard;
}

} // namespace

void watchClicks()
{
    instance();
}

void ignoreSecondClick(bool briefly)
{
    instance()->arm(briefly);
}

} // namespace ks
