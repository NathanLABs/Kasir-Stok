#include "app/ui/secondclick.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QMouseEvent>
#include <QPointer>
#include <QWidget>
#include <QWindow>

namespace ks {

namespace {

// Memeriksa klik waktu baru datang ke jendelanya, sebelum diteruskan ke tombol di dalamnya. Klik yang diabaikan jadi
// tidak memindahkan fokus keyboard.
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
            forget(); // tampilannya bisa berganti karena ini, bukan karena klik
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
            // Jedanya dihitung sejak akibat kliknya selesai, karena memeriksa PIN atau menyimpan bisa lama.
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
            forget(); // hanya menutup daftar pilihan; Qt mengulang klik ini untuk yang ada di bawahnya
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
                m_since.start(); // selama masih diklik cepat, semuanya susulan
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

    QPointer<QWidget> m_target; // yang terkena klik pertama; kosong kalau sudah dihapus
    QPoint m_where;
    QElapsedTimer m_since;
    bool m_working = false;  // akibat klik pertama belum selesai
    bool m_replaced = false; // artinya sudah berganti, walau bendanya sama
    bool m_briefly = false;  // susulannya hanya selama satu jeda
    bool m_ignoring = false; // klik yang sedang ditekan diabaikan, begitu juga waktu dilepas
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
