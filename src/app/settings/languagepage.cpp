#include "app/settings/languagepage.h"

#include "app/language.h"
#include "app/ui/controls.h"
#include "app/ui/toast.h"

#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

LanguagePage::LanguagePage(AppContext &context) : SettingsPage(context), m_choice(new Segmented)
{
    m_choice->setObjectName(u"language.choice"_s);
    m_choice->setMaximumWidth(420);
    m_choice->setOptions({u"Bahasa Indonesia"_s, u"English"_s}); // nama bahasanya sendiri tidak diterjemahkan
    auto *note = makeLabel({}, "soft");
    note->setWordWrap(true);
    auto *page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);
    auto *card = addCard(page);
    card->addWidget(m_choice);
    card->addWidget(note);
    page->addStretch();
    connect(m_choice, &Segmented::changed, this, [this](int index) {
        const auto code = index == 1 ? u"en"_s : u"id"_s;
        if (const auto saved = m_context.settings().setLanguage(code); !saved.ok()) {
            toast(this, errorText(saved.error()));
            refresh();
            return;
        }
        if (auto *language = LanguageManager::instance())
            language->set(code);
    });
    live([=, this] {
        m_choice->setAccessibleName(tr("Bahasa"));
        note->setText(tr("Semua layar, pesan, dan struk ikut berganti. Nama barang dan kategori yang kamu buat tidak diterjemahkan."));
    });
}

void LanguagePage::refresh()
{
    m_choice->setCurrent(uiLanguage() == u"en"_s ? 1 : 0);
}

} // namespace ks
