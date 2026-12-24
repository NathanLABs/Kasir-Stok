#pragma once

#include "app/settings/page.h"

namespace ks {

class Segmented;

// Bahasa aplikasi, langsung berlaku.
class LanguagePage : public SettingsPage
{
    Q_OBJECT
public:
    explicit LanguagePage(AppContext &context);

    QString title() const override { return tr("Bahasa"); }
    void refresh() override;

private:
    Segmented *m_choice;
};

} // namespace ks
