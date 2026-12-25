#pragma once

#include <QObject>
#include <QPointer>
#include <QWidget>

class QApplication;

namespace ks {

class FocusRing : public QObject
{
    Q_OBJECT
public:
    explicit FocusRing(QApplication *app);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void follow(QWidget *widget);
    void place();

    QPointer<QWidget> m_target;
    QPointer<QWidget> m_ring;
    bool m_keyboard = false;
};

} // namespace ks
