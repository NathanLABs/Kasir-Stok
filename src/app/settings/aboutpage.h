#pragma once

#include "app/settings/page.h"

namespace ks {

// Versi, pembuat, lisensi, dan letak datanya.
class AboutPage : public SettingsPage
{
    Q_OBJECT
public:
    explicit AboutPage(AppContext &context);

    QString title() const override { return tr("Tentang dan lisensi"); }
};

} // namespace ks
