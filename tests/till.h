#pragma once

#include "app/mainwindow.h"
#include "app/screens/cashier.h"
#include "app/screens/rack.h"
#include "app/sound.h"
#include "app/ui/controls.h"
#include "uisupport.h"

#include <QWindow>

// Meja kasir yang menerima ketikan lewat jendelanya, seperti dari Windows: tiap tombol membawa waktunya sendiri.
struct Till
{
    explicit Till(bool owner = false) : window(*shop.context)
    {
        window.enter(owner ? shop.owner() : shop.cashier());
        window.resize(1366, 688);
        window.show();
        if (!QTest::qWaitForWindowActive(&window))
            qFatal("Jendela tidak aktif");
        screen = window.findChild<ks::CashierScreen *>();
        search = get<QLineEdit>("cashier.search");
    }

    void press(int key, const QString &text, int gap, bool repeated = false)
    {
        now += gap;
        for (const auto type : {QEvent::KeyPress, QEvent::KeyRelease}) {
            QKeyEvent event(type, key, Qt::NoModifier, text, repeated);
            event.setTimestamp(quint64(now));
            QCoreApplication::sendEvent(target ? target : window.windowHandle(), &event);
        }
    }
    void type(const QString &text, int gap)
    {
        for (const QChar c : text)
            press(c.toUpper().unicode(), c, gap);
    }
    void human(const QString &text) { type(text, 120); }
    void scan(const QString &code, int suffix = Qt::Key_Return)
    {
        now += 500;
        type(code, 5);
        press(suffix, suffix == Qt::Key_Tab ? QStringLiteral("\t") : QStringLiteral("\r"), 5);
    }

    void shortcut(Qt::Key key, Qt::KeyboardModifiers modifiers = {})
    {
        QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : &window, key, modifiers);
    }
    void add(const char *key) { screen->addUnit(shop.id(key), shop.item(key).base().id); }
    QString barcode(const char *key, int unit = 0) { return shop.item(key).units[unit].barcode; }
    const QList<ks::CartLine> &lines() { return screen->cart().lines; }
    template <class T>
    T *get(const char *name) { return find<T>(&window, QString::fromLatin1(name)); }
    bool paying() { return get<ks::MoneyEdit>("pay.received")->isVisible(); }
    qint64 sales() { return shop.context->reports().summary({{2026, 12, 23}, {2026, 12, 23}}).sales; }

    UiShop shop;
    ks::MainWindow window;
    ks::CashierScreen *screen;
    QLineEdit *search;
    QWindow *target = nullptr;
    qint64 now = 10'000;
};
