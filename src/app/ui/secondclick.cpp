#include "app/ui/secondclick.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QPointer>

namespace ks {

namespace {

class SecondClick : public QObject
{
public:
    explicit SecondClick(QObject *parent) : QObject(parent) { qApp->installEventFilter(this); }

    void arm()
    {
        if (within(m_clicked))
            m_armed.start();
    }

protected:
    bool eventFilter(QObject *, QEvent *event) override
    {
        const auto type = event->type();
        if (type == QEvent::KeyPress)
            m_clicked.invalidate(); // tampilannya berganti karena keyboard
        if (type != QEvent::MouseButtonPress && type != QEvent::MouseButtonDblClick && type != QEvent::MouseButtonRelease)
            return false;
        const auto where = static_cast<QMouseEvent *>(event)->globalPosition().toPoint();
        if (within(m_armed) && (where - m_where).manhattanLength() < 2 * QApplication::startDragDistance())
            return true;
        m_armed.invalidate();
        m_where = where;
        m_clicked.start();
        return false;
    }

private:
    static bool within(const QElapsedTimer &since)
    {
        const int pause = QApplication::doubleClickInterval();
        return pause > 0 && since.isValid() && !since.hasExpired(pause);
    }

    QPoint m_where;
    QElapsedTimer m_clicked; // klik terakhir yang diteruskan
    QElapsedTimer m_armed;   // sejak tampilannya berganti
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

void ignoreSecondClick()
{
    instance()->arm();
}

} // namespace ks
