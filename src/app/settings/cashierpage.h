#pragma once

#include "app/settings/page.h"

class QCheckBox;

namespace ks {

class MoneyEdit;
class Segmented;

// Aturan jualan: pembulatan timbangan, batas diskon, dan bunyi scan.
class CashierPage : public SettingsPage
{
    Q_OBJECT
public:
    explicit CashierPage(AppContext &context);

    QString title() const override { return tr("Kasir", "bagian pengaturan"); }
    void refresh() override;
    bool isDirty() const override;
    bool save() override;

private:
    CashierSettings chosen() const;

    Segmented *m_step;
    MoneyEdit *m_limit;
    QCheckBox *m_sound;
};

} // namespace ks
