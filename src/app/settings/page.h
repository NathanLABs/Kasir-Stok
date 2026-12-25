#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QVBoxLayout;

namespace ks {

class SettingsPage : public Screen
{
    Q_OBJECT
public:
    explicit SettingsPage(AppContext &context) : m_context(context) {}

    virtual QString title() const = 0;
    virtual bool save() { return true; }
    bool canLeave() override;

signals:
    void shopChanged();
    void restored();

protected:
    static QVBoxLayout *addCard(QVBoxLayout *page, QWidget *title = nullptr);

    AppContext &m_context;
};

} // namespace ks
