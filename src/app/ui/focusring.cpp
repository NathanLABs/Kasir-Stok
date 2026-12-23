#include "app/ui/focusring.h"

#include "app/ui/rail.h"
#include "app/ui/theme.h"

#include <QAbstractButton>
#include <QApplication>
#include <QKeyEvent>
#include <QPainter>

namespace ks {

namespace {

constexpr int kGap = 5;

class Ring : public QWidget
{
public:
    explicit Ring(QWidget *window) : QWidget(window)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents);
        setFocusPolicy(Qt::NoFocus);
        setObjectName(QStringLiteral("focusring"));
    }

    QColor color;
    qreal radius = 12;

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(QPen(color, 3));
        p.drawRoundedRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5), radius + 3, radius + 3);
    }
};

} // namespace

FocusRing::FocusRing(QApplication *app) : QObject(app)
{
    app->installEventFilter(this);
    connect(app, &QApplication::focusChanged, this, [this](QWidget *, QWidget *now) { follow(now); });
}

bool FocusRing::eventFilter(QObject *object, QEvent *event)
{
    switch (event->type()) {
    case QEvent::KeyPress: {
        const int key = static_cast<QKeyEvent *>(event)->key();
        if (key == Qt::Key_Tab || key == Qt::Key_Backtab || (key >= Qt::Key_Left && key <= Qt::Key_Down))
            m_keyboard = true;
        break;
    }
    case QEvent::MouseButtonPress:
        m_keyboard = false;
        if (m_ring)
            m_ring->hide();
        break;
    case QEvent::Move:
    case QEvent::Resize:
        if (object == m_target)
            place();
        break;
    case QEvent::Hide:
        if (object == m_target && m_ring)
            m_ring->hide();
        break;
    default:
        break;
    }
    return QObject::eventFilter(object, event);
}

void FocusRing::follow(QWidget *widget)
{
    if (m_ring)
        m_ring->hide();
    m_target = m_keyboard && qobject_cast<QAbstractButton *>(widget) ? widget : nullptr;
    place();
}

void FocusRing::place()
{
    if (!m_target || !m_target->isVisible())
        return;
    auto *window = m_target->window();
    if (!m_ring || m_ring->parentWidget() != window) {
        delete m_ring;
        m_ring = new Ring(window);
    }
    auto *ring = static_cast<Ring *>(m_ring.data());
    const bool onRail = m_target->parentWidget() && qobject_cast<Rail *>(m_target->parentWidget());
    ring->color = theme::color(onRail ? theme::Token::White : theme::Token::Focus);
    ring->radius = qMin(18, m_target->height() / 2);
    ring->setGeometry(QRect(m_target->mapTo(window, QPoint(0, 0)), m_target->size()).adjusted(-kGap, -kGap, kGap, kGap));
    ring->raise();
    ring->show();
    ring->update();
}

} // namespace ks
