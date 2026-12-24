#include "app/settings/page.h"

#include "app/dialogs/unsaved.h"
#include "app/ui/controls.h"

#include <QVBoxLayout>

namespace ks {

bool SettingsPage::canLeave()
{
    if (!isDirty())
        return true;
    switch (askUnsaved(this, tr("Simpan dulu perubahan di %1?").arg(title()))) {
    case Unsaved::Save:
        return save();
    case Unsaved::Discard:
        refresh();
        return true;
    case Unsaved::Stay:
        break;
    }
    return false;
}

QVBoxLayout *SettingsPage::addCard(QVBoxLayout *page, QWidget *title)
{
    auto *card = makePanel("white");
    auto *layout = new QVBoxLayout(card);
    layout->setContentsMargins(22, 18, 22, 20);
    layout->setSpacing(12);
    if (title)
        layout->addWidget(title);
    page->addWidget(card);
    return layout;
}

} // namespace ks
