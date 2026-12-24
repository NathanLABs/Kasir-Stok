#pragma once

#include "app/settings/page.h"

class QVBoxLayout;

namespace ks {

// Kasir, PIN, dan kode pemulihan.
class PeoplePage : public SettingsPage
{
    Q_OBJECT
public:
    explicit PeoplePage(AppContext &context);

    QString title() const override { return tr("Pengguna dan PIN"); }
    void refresh() override;
    void retranslate() override;

private:
    void add();
    void changePinOf(const User &user);
    void toggle(const User &user);
    void newCode();

    QWidget *m_people = nullptr;
    QVBoxLayout *m_list;
};

} // namespace ks
