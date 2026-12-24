#include "app/settings/peoplepage.h"

#include "app/dialogs/ownerpin.h"
#include "app/dialogs/person.h"
#include "app/ui/controls.h"
#include "app/ui/recoverycode.h"
#include "app/ui/toast.h"

#include <QHBoxLayout>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

PeoplePage::PeoplePage(AppContext &context) : SettingsPage(context)
{
    auto *add = new Button({}, nullptr, Button::Kind::Main);
    add->setObjectName(u"people.add"_s);
    auto *codeTitle = makeLabel({}, "heading");
    auto *codeNote = makeLabel({}, "soft");
    codeNote->setWordWrap(true);
    auto *code = new Button;
    code->setObjectName(u"people.code"_s);

    auto *page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(14);
    m_list = addCard(page);
    page->addWidget(add, 0, Qt::AlignLeft);
    auto *recovery = addCard(page, codeTitle);
    recovery->addWidget(codeNote);
    recovery->addWidget(code, 0, Qt::AlignLeft);
    page->addStretch();

    connect(add, &QPushButton::clicked, this, &PeoplePage::add);
    connect(code, &QPushButton::clicked, this, &PeoplePage::newCode);
    live([=] {
        add->setLabel(tr("Tambah kasir"));
        codeTitle->setText(tr("Kode pemulihan"));
        codeNote->setText(tr("Dipakai kalau PIN Pemilik lupa. Buat yang baru kalau catatannya hilang atau pernah dilihat orang lain."));
        code->setLabel(tr("Buat kode baru"));
    });
}

void PeoplePage::retranslate()
{
    Screen::retranslate();
    if (m_people)
        refresh();
}

void PeoplePage::refresh()
{
    if (m_people) {
        m_people->hide();
        m_people->setEnabled(false);
        for (auto *child : m_people->findChildren<QWidget *>())
            child->setObjectName({});
        m_people->deleteLater(); // bisa dipanggil dari tombol di dalamnya
    }
    m_people = new QWidget;
    auto *rows = new QVBoxLayout(m_people);
    rows->setContentsMargins(0, 0, 0, 0);
    rows->setSpacing(8);
    const auto users = m_context.auth().users(true);
    for (int i = 0; i < users.size(); ++i) {
        const auto &user = users[i];
        const bool owner = user.role == Role::Owner;
        auto *row = makePanel("quiet");
        auto *layout = new QHBoxLayout(row);
        layout->setContentsMargins(16, 10, 10, 10);
        layout->setSpacing(8);
        auto *texts = new QVBoxLayout;
        texts->setSpacing(0);
        texts->addWidget(makeLabel(user.name, "strong"));
        texts->addWidget(makeLabel(!user.active ? tr("Nonaktif") : owner ? tr("Pemilik") : tr("Kasir", "peran"), "note"));
        layout->addLayout(texts, 1);
        auto *pin = new Button(tr("Ganti PIN"), nullptr, Button::Kind::White);
        pin->setObjectName(u"people.pin.%1"_s.arg(i));
        connect(pin, &QPushButton::clicked, this, [this, user] { changePinOf(user); });
        layout->addWidget(pin);
        if (!owner) {
            auto *active = new Button(user.active ? tr("Nonaktifkan") : tr("Aktifkan lagi"), nullptr,
                                      user.active ? Button::Kind::DangerWhite : Button::Kind::White);
            active->setObjectName(u"people.active.%1"_s.arg(i));
            connect(active, &QPushButton::clicked, this, [this, user] { toggle(user); });
            layout->addWidget(active);
        }
        rows->addWidget(row);
    }
    m_list->addWidget(m_people);
}

void PeoplePage::add()
{
    if (const auto name = addCashierDialog(this, m_context)) {
        toast(this, tr("%1 bisa masuk mulai sekarang.").arg(*name));
        refresh();
    }
}

void PeoplePage::changePinOf(const User &user)
{
    if (changePinDialog(this, m_context, user))
        toast(this, tr("PIN %1 sudah diganti.").arg(user.name));
}

void PeoplePage::toggle(const User &user)
{
    const auto done = m_context.auth().setActive(user.id, !user.active, m_context.actor());
    if (!done.ok())
        toast(this, errorText(done.error()));
    else
        toast(this, (user.active ? tr("%1 tidak bisa masuk lagi. Transaksinya tetap tercatat.") : tr("%1 bisa masuk lagi.")).arg(user.name));
    refresh();
}

void PeoplePage::newCode()
{
    if (!askOwner(this, m_context.auth(), tr("Buat kode pemulihan baru?"), tr("Kode yang lama langsung tidak berlaku.")))
        return;
    const auto code = m_context.auth().renewRecoveryCode(m_context.actor());
    if (code.ok())
        showNewRecoveryCode(this, code.value());
    else
        toast(this, errorText(code.error()));
}

} // namespace ks
