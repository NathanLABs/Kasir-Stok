#include "app/settings/shoppage.h"

#include "app/ui/controls.h"
#include "app/ui/imagepicker.h"
#include "app/ui/toast.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

ShopPage::ShopPage(AppContext &context)
    : SettingsPage(context), m_name(new QLineEdit), m_address(new QLineEdit), m_phone(new QLineEdit), m_footer(new QLineEdit),
      m_logo(new ImagePicker({})), m_qris(new ImagePicker({}))
{
    const std::tuple<QLineEdit *, QString, int> edits[] = {
        {m_name, u"shop.name"_s, longest::kShopName},
                                                        {m_address, u"shop.address"_s, longest::kAddress},
                                                        {m_phone, u"shop.phone"_s, longest::kPhone},
                                                        {m_footer, u"shop.footer"_s, longest::kFooter}};
    for (const auto &[edit, name, length] : edits) {
        edit->setObjectName(name);
        edit->setMaxLength(length);
    }
    m_logo->setObjectName(u"shop.logo"_s);
    m_qris->setObjectName(u"shop.qris"_s);
    m_nameField = new Field({}, m_name);
    auto *address = new Field({}, m_address);
    auto *phone = new Field({}, m_phone);
    auto *footer = new Field({}, m_footer);
    auto *note = makeLabel({}, "soft");
    note->setWordWrap(true);
    auto *save = new Button({}, nullptr, Button::Kind::Main);
    save->setObjectName(u"shop.save"_s);
    save->setFixedHeight(46);

    auto *page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(14);
    auto *card = addCard(page);
    auto *row = new QHBoxLayout;
    row->setSpacing(12);
    row->addWidget(m_nameField, 3);
    row->addWidget(phone, 2);
    card->addLayout(row);
    card->addWidget(address);
    card->addWidget(footer);
    auto *pictures = addCard(page);
    auto *both = new QHBoxLayout;
    both->setSpacing(20);
    both->addWidget(m_logo, 1);
    both->addWidget(m_qris, 1);
    pictures->addLayout(both);
    pictures->addWidget(note);
    page->addWidget(save, 0, Qt::AlignLeft);
    page->addStretch();

    connect(m_name, &QLineEdit::textChanged, this, [this] { m_nameField->setError({}); });
    connect(save, &QPushButton::clicked, this, [this] { this->save(); });
    live([=, this] {
        m_nameField->setLabel(tr("Nama toko"));
        phone->setLabel(tr("Telepon"));
        address->setLabel(tr("Alamat"));
        footer->setLabel(tr("Kalimat penutup struk"));
        m_logo->setTitle(tr("Logo di struk"));
        m_qris->setTitle(tr("Gambar QRIS"));
        m_logo->retranslate();
        m_qris->retranslate();
        note->setText(tr("Gambar QRIS tampil di layar pembayaran. Struk hanya bisa hitam putih, jadi logo berwarna dicetak hitam."));
        save->setLabel(tr("Simpan info toko"));
    });
}

void ShopPage::refresh()
{
    const auto shop = m_context.settings().shop();
    m_name->setText(shop.name);
    m_address->setText(shop.address);
    m_phone->setText(shop.phone);
    m_footer->setText(shop.footer);
    m_savedLogo = m_context.settings().asset(AssetKey::Logo);
    m_savedQris = m_context.settings().asset(AssetKey::Qris);
    m_logo->setImage(m_savedLogo);
    m_qris->setImage(m_savedQris);
}

ShopInfo ShopPage::info() const
{
    return {m_name->text().simplified(), m_address->text().simplified(), m_phone->text().simplified(), m_footer->text().simplified()};
}

bool ShopPage::isDirty() const
{
    const auto now = info(), saved = m_context.settings().shop();
    return now.name != saved.name || now.address != saved.address || now.phone != saved.phone || now.footer != saved.footer
        || m_logo->image() != m_savedLogo || m_qris->image() != m_savedQris;
}

bool ShopPage::save()
{
    if (info().name.isEmpty()) {
        m_nameField->setError(errorText({ErrorCode::NameRequired}));
        m_name->setFocus();
        return false;
    }
    auto &settings = m_context.settings();
    for (const auto &saved : {settings.setShop(info()), settings.setAsset(AssetKey::Logo, m_logo->image()),
                              settings.setAsset(AssetKey::Qris, m_qris->image())}) {
        if (!saved.ok()) {
            toast(this, errorText(saved.error()));
            return false;
        }
    }
    refresh();
    toast(this, tr("Info toko disimpan."));
    emit shopChanged();
    return true;
}

} // namespace ks
