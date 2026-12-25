#include "app/settings/backuppage.h"

#include "app/backupscheduler.h"
#include "app/dialogs/restorebackup.h"
#include "app/language.h"
#include "app/ui/controls.h"
#include "app/ui/toast.h"

#include <QDesktopServices>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QUrl>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

BackupPage::BackupPage(AppContext &context)
    : SettingsPage(context), m_status(makeLabel({}, "strong")), m_where(makeLabel({}, "soft")), m_problemBox(makePanel("warn")),
      m_problem(makeLabel({})), m_now(new Button({}, nullptr, Button::Kind::Main)), m_copy(new Button), m_extra(makeLabel({})),
      m_noFolder(new Button({}, nullptr, Button::Kind::Danger))
{
    m_chooseFolder = [this] { return QFileDialog::getExistingDirectory(this); };
    m_chooseFile = [this] { return QFileDialog::getOpenFileName(this, {}, m_context.backup().folder(), u"Kasir Stok (*.db)"_s); };
    m_status->setObjectName(u"backup.status"_s);
    m_now->setObjectName(u"backup.now"_s);
    m_noFolder->setObjectName(u"backup.noFolder"_s);
    m_copy->setObjectName(u"backup.copy"_s);
    auto *open = new Button;
    auto *folder = new Button;
    folder->setObjectName(u"backup.folder"_s);
    auto *restore = new Button({}, nullptr, Button::Kind::Danger);
    restore->setObjectName(u"backup.restore"_s);
    auto *dailyTitle = makeLabel({}, "heading");
    auto *extraTitle = makeLabel({}, "heading");
    auto *extraNote = makeLabel({}, "soft");
    auto *restoreTitle = makeLabel({}, "heading");
    auto *restoreNote = makeLabel({}, "soft");
    for (auto *label : {m_where, m_problem, m_extra, extraNote, restoreNote})
        label->setWordWrap(true);
    auto *problem = new QVBoxLayout(m_problemBox);
    problem->setContentsMargins(16, 12, 16, 12);
    problem->addWidget(m_problem);

    const auto rowOf = [](std::initializer_list<QWidget *> buttons) {
        auto *row = new QHBoxLayout;
        row->setSpacing(8);
        for (auto *button : buttons)
            row->addWidget(button);
        row->addStretch();
        return row;
    };
    auto *page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(14);
    auto *daily = addCard(page, dailyTitle);
    daily->addWidget(m_status);
    daily->addWidget(m_problemBox);
    daily->addWidget(m_where);
    daily->addLayout(rowOf({m_now, m_copy, open}));
    auto *extra = addCard(page, extraTitle);
    extra->addWidget(m_extra);
    extra->addWidget(extraNote);
    extra->addLayout(rowOf({folder, m_noFolder}));
    auto *restoring = addCard(page, restoreTitle);
    restoring->addWidget(restoreNote);
    restoring->addLayout(rowOf({restore}));
    page->addStretch();

    connect(m_now, &QPushButton::clicked, this, &BackupPage::backUpNow);
    connect(m_copy, &QPushButton::clicked, this, &BackupPage::copyTo);
    connect(open, &QPushButton::clicked, this, [this] { QDesktopServices::openUrl(QUrl::fromLocalFile(m_context.backup().folder())); });
    connect(folder, &QPushButton::clicked, this, &BackupPage::pickFolder);
    connect(m_noFolder, &QPushButton::clicked, this, &BackupPage::dropFolder);
    connect(restore, &QPushButton::clicked, this, &BackupPage::restore);
    connect(&m_context.scheduler(), &BackupScheduler::finished, this, [this] {
        refresh();
        if (std::exchange(m_asked, false) && isVisible()) {
            const auto &trouble = m_context.scheduler().problem();
            toast(this, trouble ? errorText(*trouble) : tr("Cadangan selesai dan sudah diperiksa."));
        }
    });
    connect(&m_context.scheduler(), &BackupScheduler::copied, this, [this](const Result<QString> &saved) {
        refresh();
        toast(this, saved.ok() ? tr("Salinannya disimpan sebagai %1.").arg(QFileInfo(saved.value()).fileName()) : errorText(saved.error()));
    });
    live([=, this] {
        dailyTitle->setText(tr("Cadangan harian"));
        m_now->setLabel(tr("Cadangkan sekarang"));
        m_copy->setLabel(tr("Simpan salinan ke folder lain"));
        open->setLabel(tr("Buka foldernya"));
        extraTitle->setText(tr("Salin juga ke flashdisk atau folder lain"));
        extraNote->setText(tr("Kalau komputer ini rusak atau hilang, datamu masih ada di sana. Flashdisk dikenali walau huruf drivenya berubah."));
        folder->setLabel(tr("Pilih folder"));
        m_noFolder->setLabel(tr("Jangan dipakai lagi"));
        restoreTitle->setText(tr("Pulihkan data"));
        restoreNote->setText(tr("Mengganti semua data sekarang dengan isi satu cadangan, misalnya setelah pindah komputer."));
        restore->setLabel(tr("Pilih cadangan"));
    });
}

void BackupPage::retranslate()
{
    Screen::retranslate();
    refresh();
}

void BackupPage::refresh()
{
    const auto backups = m_context.backup().daily();
    if (backups.isEmpty())
        m_status->setText(tr("Belum pernah dicadangkan"));
    else
        m_status->setText(tr("Terakhir %1 pukul %2").arg(uiDate(backups.first().madeAt.date()), uiTime(backups.first().madeAt)));
    m_where->setText(tr("Dibuat otomatis waktu aplikasi dibuka, waktu hari berganti, dan waktu ditutup. 30 terakhir disimpan di %1")
                         .arg(breakablePath(m_context.backup().folder())));
    const auto &trouble = m_context.scheduler().problem();
    m_problemBox->setVisible(trouble.has_value());
    m_problem->setText(trouble ? errorText(*trouble) : QString());
    for (auto *button : {m_now, m_copy})
        button->setEnabled(!m_context.scheduler().isRunning());
    const auto extra = m_context.settings().backup().extraFolder;
    auto where = extra.isEmpty() ? tr("Belum dipilih") : breakablePath(extra);
    if (const auto own = m_context.scheduler().ownFolder(); !extra.isEmpty() && !own.isEmpty())
        where += u'\n' + tr("Folder itu berisi cadangan lain, jadi toko ini memakai folder sendiri: %1").arg(breakablePath(own));
    m_extra->setText(where);
    m_noFolder->setVisible(!extra.isEmpty());
}

void BackupPage::backUpNow()
{
    m_asked = true;
    m_context.scheduler().run();
    refresh();
}

void BackupPage::copyTo()
{
    const auto folder = m_chooseFolder();
    if (folder.isEmpty())
        return;
    m_context.scheduler().copyTo(folder); // di belakang layar, karena flashdisk bisa lambat
    refresh();
}

void BackupPage::pickFolder()
{
    const auto folder = m_chooseFolder();
    if (folder.isEmpty())
        return;
    const auto saved = m_context.settings().setBackup(m_context.backup().target(folder));
    if (!saved.ok()) {
        toast(this, errorText(saved.error()));
        return;
    }
    backUpNow(); // langsung dicoba, supaya folder yang salah ketahuan sekarang
}

void BackupPage::dropFolder()
{
    (void)m_context.settings().setBackup({});
    m_context.scheduler().run(); // peringatan tentang folder itu ikut hilang
    refresh();
}

void BackupPage::restore()
{
    const auto file = m_chooseFile();
    if (file.isEmpty())
        return;
    const auto info = m_context.backup().inspect(file);
    if (!info.ok())
        toast(this, errorText(info.error()));
    else if (restoreBackupDialog(this, m_context, info.value()))
        emit restored();
}

} // namespace ks
