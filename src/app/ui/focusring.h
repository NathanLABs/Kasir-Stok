#pragma once

#include <QObject>
#include <QPointer>
#include <QWidget>

class QApplication;

namespace ks {

// Lingkar tebal di sekitar kontrol yang sedang dipilih keyboard. Tidak muncul kalau memakai mouse,
// dan tidak dipakai kotak isian karena garisnya sendiri sudah berubah.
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
