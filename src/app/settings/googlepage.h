#pragma once

#include "app/settings/page.h"

class QCheckBox;
class QFrame;
class QLabel;

namespace ks {

class Button;

class GooglePage : public SettingsPage
{
    Q_OBJECT
public:
    explicit GooglePage(AppContext &context);

    QString title() const override { return QStringLiteral("Google Sheets"); }
    void refresh() override;
    void retranslate() override;

private:
    void signIn();
    void signOut();
    void showStatus();

    QLabel *m_account;
    QLabel *m_accountNote;
    Button *m_signIn, *m_signOut;
    QWidget *m_monthly;
    QCheckBox *m_automatic;
    QLabel *m_status;
    QFrame *m_problemBox;
    QLabel *m_problem;
    Button *m_now, *m_open;
};

} // namespace ks
