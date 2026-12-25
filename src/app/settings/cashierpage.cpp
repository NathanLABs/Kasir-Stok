#include "app/settings/cashierpage.h"

#include "app/ui/controls.h"
#include "app/ui/toast.h"

#include <QCheckBox>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {
constexpr Rupiah kSteps[] = {0, 100, 500};
}

CashierPage::CashierPage(AppContext &context) : SettingsPage(context), m_step(new Segmented), m_limit(new MoneyEdit), m_sound(new QCheckBox), m_opening(new QCheckBox)
{
    m_step->setObjectName(u"cashier.step"_s);
    m_limit->setObjectName(u"cashier.limit"_s);
    m_limit->setMaximumWidth(220);
    m_sound->setObjectName(u"cashier.sound"_s);
    m_opening->setObjectName(u"cashier.opening"_s);
    auto *step = new Field({}, m_step);
    auto *stepNote = makeLabel({}, "soft");
    stepNote->setWordWrap(true);
    auto *limit = new Field({}, m_limit);
    auto *limitNote = makeLabel({}, "soft");
    limitNote->setWordWrap(true);
    auto *save = new Button({}, nullptr, Button::Kind::Main);
    save->setObjectName(u"cashier.save"_s);
    save->setFixedHeight(46);

    auto *page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(14);
    auto *weighing = addCard(page);
    weighing->addWidget(step);
    weighing->addWidget(stepNote);
    auto *discount = addCard(page);
    discount->addWidget(limit);
    discount->addWidget(limitNote);
    auto *habits = addCard(page);
    habits->addWidget(m_opening);
    habits->addWidget(m_sound);
    page->addWidget(save, 0, Qt::AlignLeft);
    page->addStretch();

    connect(save, &QPushButton::clicked, this, [this] { this->save(); });
    live([=, this] {
        step->setLabel(tr("Pembulatan harga timbangan dan takaran"));
        m_step->setOptions({tr("Tidak dibulatkan"), u"Rp100"_s, u"Rp500"_s});
        stepNote->setText(tr("Contoh: 0,37 kg telur seharga 30.000 per kg menjadi 11.100, atau 11.000 kalau dibulatkan ke Rp500."));
        limit->setLabel(tr("Batas diskon kasir"));
        limitNote->setText(tr("Potongan yang lebih besar perlu PIN Pemilik. Isi 0 supaya semua diskon perlu PIN."));
        m_opening->setText(tr("Tanyakan modal awal waktu kasir dibuka"));
        m_sound->setText(tr("Berbunyi waktu scan barcode"));
        save->setLabel(tr("Simpan"));
    });
}

void CashierPage::refresh()
{
    const auto saved = m_context.settings().cashier();
    int step = 0;
    for (int i = 0; i < 3; ++i) {
        if (kSteps[i] == saved.weighStep)
            step = i;
    }
    m_step->setCurrent(step);
    m_limit->setValue(saved.discountLimit);
    m_sound->setChecked(saved.sound);
    m_opening->setChecked(saved.askOpening);
}

CashierSettings CashierPage::chosen() const
{
    return {kSteps[m_step->current()], m_limit->value(), m_sound->isChecked(), m_opening->isChecked()};
}

bool CashierPage::isDirty() const
{
    const auto now = chosen(), saved = m_context.settings().cashier();
    return now.weighStep != saved.weighStep || now.discountLimit != saved.discountLimit || now.sound != saved.sound
        || now.askOpening != saved.askOpening;
}

bool CashierPage::save()
{
    const auto saved = m_context.settings().setCashier(chosen());
    toast(this, saved.ok() ? tr("Pengaturan kasir disimpan.") : errorText(saved.error()));
    return saved.ok();
}

} // namespace ks
