#include "app/settings/googlepage.h"

#include "app/dialogs/confirm.h"
#include "app/dialogs/google.h"
#include "app/google/googlesheets.h"
#include "app/language.h"
#include "app/ui/controls.h"
#include "app/ui/toast.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

QString namesOf(const QList<QDate> &months)
{
    QStringList names;
    for (const auto &month : months)
        names << uiFormat(month, u"MMMM yyyy"_s);
    return names.join(u", "_s);
}

} // namespace

GooglePage::GooglePage(AppContext &context)
    : SettingsPage(context), m_account(makeLabel({}, "strong")), m_accountNote(makeLabel({}, "soft")), m_signIn(new Button({}, nullptr, Button::Kind::Main)),
      m_signOut(new Button({}, nullptr, Button::Kind::Danger)), m_monthly(new QWidget), m_automatic(new QCheckBox), m_status(makeLabel({}, "strong")),
      m_problemBox(makePanel("warn")), m_problem(makeLabel({})), m_now(new Button), m_open(new Button)
{
    m_account->setObjectName(u"google.account"_s);
    m_signIn->setObjectName(u"google.signIn"_s);
    m_signOut->setObjectName(u"google.signOut"_s);
    m_automatic->setObjectName(u"google.auto"_s);
    m_status->setObjectName(u"google.status"_s);
    m_now->setObjectName(u"google.now"_s);
    m_open->setObjectName(u"google.open"_s);
    auto *accountTitle = makeLabel({}, "heading");
    auto *monthlyTitle = makeLabel({}, "heading");
    auto *monthlyNote = makeLabel({}, "soft");
    auto *contentTitle = makeLabel({}, "heading");
    auto *content = makeLabel({});
    auto *other = makeLabel({}, "soft");
    auto *privacy = new Button;
    privacy->setObjectName(u"google.privacy"_s);
    for (auto *label : {m_account, m_accountNote, monthlyNote, m_status, m_problem, content, other})
        label->setWordWrap(true);
    auto *problem = new QVBoxLayout(m_problemBox);
    problem->setContentsMargins(16, 12, 16, 12);
    problem->addWidget(m_problem);

    auto *page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(14);
    auto *account = addCard(page, accountTitle);
    account->addWidget(m_account);
    account->addWidget(m_accountNote);
    account->addWidget(m_signIn, 0, Qt::AlignLeft);
    account->addWidget(m_signOut, 0, Qt::AlignLeft);
    auto *monthly = addCard(page, monthlyTitle);
    m_monthly = monthly->parentWidget();
    monthly->addWidget(m_automatic);
    monthly->addWidget(monthlyNote);
    monthly->addWidget(m_status);
    monthly->addWidget(m_problemBox);
    auto *buttons = new QHBoxLayout;
    buttons->setSpacing(8);
    buttons->addWidget(m_now);
    buttons->addWidget(m_open);
    buttons->addStretch();
    monthly->addLayout(buttons);
    auto *sent = addCard(page, contentTitle);
    sent->addWidget(content);
    sent->addWidget(other);
    sent->addWidget(privacy, 0, Qt::AlignLeft);
    page->addStretch();

    auto &google = m_context.google();
    connect(m_signIn, &QPushButton::clicked, this, &GooglePage::signIn);
    connect(m_signOut, &QPushButton::clicked, this, &GooglePage::signOut);
    connect(m_automatic, &QCheckBox::clicked, this, [this](bool on) {
        if (const auto saved = m_context.google().setAutomatic(on); !saved.ok())
            toast(this, errorText(saved.error()));
        refresh();
    });
    connect(m_now, &QPushButton::clicked, this, [this] { m_context.google().sendNow(); });
    connect(m_open, &QPushButton::clicked, this, [this] { m_context.google().open(m_context.google().lastFile()); });
    connect(privacy, &QPushButton::clicked, this, [this] {
        m_context.google().open(QUrl(tr("https://github.com/NathanLABs/Kasir-Stok/blob/main/docs/privasi.md")));
    });
    connect(&google, &GoogleSheets::changed, this, [this] {
        if (isVisible() && m_context.isOpen())
            refresh();
    });
    connect(&google, &GoogleSheets::stillAllowed, this, [this] {
        if (m_context.isOwner())
            toast(this, tr("Izinnya belum tercabut karena Google tidak bisa dihubungi. Cabut di myaccount.google.com/connections."));
    });
    live([=, this] {
        accountTitle->setText(tr("Akun Google"));
        m_signIn->setLabel(tr("Masuk dengan Google"));
        m_signOut->setLabel(tr("Keluar dari Google"));
        monthlyTitle->setText(tr("Kirim otomatis"));
        m_automatic->setText(tr("Kirim laporan setiap Tutup kasir"));
        monthlyNote->setText(tr("Satu file untuk tiap bulan, isinya diperbarui setiap kali dikirim. Kalau internetnya putus, laporannya dikirim nanti."));
        m_now->setLabel(tr("Kirim sekarang"));
        m_open->setLabel(tr("Buka filenya"));
        contentTitle->setText(tr("Yang dikirim"));
        content->setText(tr("Omzet, laba kotor, cara bayar, barang terjual, dan daftar transaksi. Nama kasir dan nama pelanggan kasbon ikut tertulis di daftar transaksi."));
        other->setText(tr("Untuk tanggal lain, pilih Ekspor di layar Laporan, lalu Google Sheets."));
        privacy->setLabel(tr("Halaman privasi"));
    });
}

void GooglePage::retranslate()
{
    Screen::retranslate();
    refresh();
}

void GooglePage::refresh()
{
    const auto &google = m_context.google();
    const bool in = google.isSignedIn();
    m_account->setText(!in ? tr("Belum masuk") : google.email().isEmpty() ? tr("Sudah masuk") : google.email());
    m_accountNote->setText(in ? tr("Laporan disimpan di Google Drive akun ini. Kasir Stok hanya bisa membuka file yang dibuatnya sendiri.")
                              : tr("Laporan bisa disimpan di Google Drive-mu, jadi bisa dibuka dari HP. Kasir Stok hanya bisa membuka file yang dibuatnya sendiri."));
    m_signIn->setVisible(!in);
    m_signOut->setVisible(in);
    m_monthly->setVisible(in || google.automatic());
    showStatus();
}

void GooglePage::showStatus()
{
    const auto &google = m_context.google();
    const bool on = google.automatic();
    m_automatic->setChecked(on);
    const auto last = google.lastSent();
    QString text;
    if (google.isUpdating())
        text = tr("Sedang mengirim…");
    else if (!google.waiting().isEmpty())
        text = tr("Menunggu dikirim: %1").arg(namesOf(google.waiting()));
    else if (last)
        text = tr("Terakhir terkirim %1 pukul %2").arg(uiDate(last->date()), uiTime(*last));
    else
        text = tr("Belum pernah terkirim. Berikutnya waktu Tutup kasir.");
    m_status->setText(text);
    m_status->setVisible(on);
    const auto problem = google.needsOwner() ? google.needsOwner() : google.problem();
    m_problemBox->setVisible(on && problem && !google.isUpdating());
    if (const auto refused = google.refused(); problem && google.isSignedIn() && !refused.isEmpty())
        m_problem->setText(tr("Google menolak laporan %1. Cek sisa ruang Google Drive-mu. Kalau filenya dikunci, buka dulu kuncinya.").arg(namesOf(refused)));
    else
        m_problem->setText(problem ? errorText(*problem) : QString());
    m_now->setVisible(on && google.isSignedIn());
    m_now->setEnabled(!google.isUpdating());
    m_open->setVisible(on && !google.lastFile().isEmpty());
}

void GooglePage::signIn()
{
    if (signInToGoogle(this, m_context))
        toast(this, tr("Sudah masuk ke Google."));
}

void GooglePage::signOut()
{
    if (confirm(this, tr("Keluar dari Google?"), tr("Laporan tidak dikirim lagi. File yang sudah terkirim tetap ada di Google Drive-mu."), tr("Keluar")))
        m_context.google().signOut();
}

} // namespace ks
