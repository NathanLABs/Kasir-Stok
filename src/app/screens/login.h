#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

#include <QTimer>

class QLabel;
class QScrollArea;
class QVBoxLayout;

namespace ks {

class Button;
class EnamelPanel;
class PinPad;

// Memilih nama lalu memasukkan PIN.
class LoginScreen : public Screen
{
    Q_OBJECT
public:
    explicit LoginScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override;
    void retranslate() override;

signals:
    void loggedIn(const ks::User &user);

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    void select(qint64 id);
    void tryPin(const QString &pin);
    void updateLock();
    void forgot();
    void fitPeople();

    AppContext &m_context;
    EnamelPanel *m_panel;
    QVBoxLayout *m_column;
    QWidget *m_users;
    QScrollArea *m_people; // tempat m_users
    PinPad *m_pad;
    QLabel *m_message;
    QList<std::pair<User, Button *>> m_buttons;
    qint64 m_selected = 0;
    QTimer m_tick;
};

} // namespace ks
