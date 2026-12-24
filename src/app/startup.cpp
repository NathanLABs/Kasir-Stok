#include "app/startup.h"

#include "app/backupscheduler.h"
#include "app/language.h"
#include "app/singleinstance.h"
#include "app/ui/dialog.h"

#include <QCoreApplication>
#include <QFileDialog>

#include <windows.h>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

struct Startup
{
    Q_DECLARE_TR_FUNCTIONS(Startup)
};

// Lokasi cadangan yang dipilih, atau kosong untuk menutup aplikasi.
QString askBackup(BackupService &backup, QWidget *parent, const QString &problem)
{
    Dialog dialog(parent, Startup::tr("Data toko rusak"));
    dialog.back()->setLabel(Startup::tr("Tutup aplikasi"));
    dialog.addText(Startup::tr("Data toko tidak bisa dibaca. File yang rusak tetap disimpan, tidak dihapus."));
    dialog.setError(problem);
    if (const auto healthy = backup.latestHealthy()) {
        dialog.addText(Startup::tr("Cadangan terakhir yang sehat dibuat %1 pukul %2, berisi %3 barang. "
                                   "Penjualan setelah itu tidak ada di cadangan ini.")
                           .arg(uiDate(healthy->madeAt.date()), uiTime(healthy->madeAt), QString::number(healthy->itemCount)));
        dialog.addAction(Startup::tr("Pulihkan cadangan ini"));
        return dialog.exec() == QDialog::Accepted ? healthy->path : QString();
    }
    dialog.addText(Startup::tr("Belum ada cadangan yang sehat di komputer ini. Pasang flashdisk cadangan, lalu pilih filenya."));
    dialog.addAction(Startup::tr("Pilih file cadangan"));
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return QFileDialog::getOpenFileName(parent, Startup::tr("Pilih file cadangan"), {}, u"Kasir Stok (*.db)"_s);
}

enum class Missing { Restore, StartNew, Close };

// Belum ada toko di datanya, padahal cadangannya ada: file datanya terhapus, bukan toko baru.
Missing askMissing(const BackupInfo &healthy, QWidget *parent, const QString &problem)
{
    Dialog dialog(parent, Startup::tr("Data toko tidak ditemukan"));
    dialog.back()->setLabel(Startup::tr("Tutup aplikasi"));
    dialog.addText(Startup::tr("File datanya mungkin terhapus atau dipindahkan antivirus. Di komputer ini masih ada cadangan yang dibuat %1 "
                               "pukul %2, berisi %3 barang.")
                       .arg(uiDate(healthy.madeAt.date()), uiTime(healthy.madeAt), QString::number(healthy.itemCount)));
    dialog.setError(problem);
    auto answer = Missing::Close;
    auto *fresh = dialog.addChoice(Startup::tr("Mulai toko baru"), Button::Kind::Plain);
    fresh->setObjectName(u"startup.new"_s);
    QObject::connect(fresh, &QPushButton::clicked, &dialog, [&] {
        answer = Missing::StartNew;
        dialog.reject();
    });
    dialog.addAction(Startup::tr("Pulihkan"));
    return dialog.exec() == QDialog::Accepted ? Missing::Restore : answer;
}

} // namespace

std::unique_ptr<AppContext> openWithRecovery(const QString &dataDir, QWidget *parent)
{
    QString problem;
    for (;;) {
        auto opened = AppContext::open(dataDir);
        if (opened.ok()) {
            auto context = opened.take();
            const auto healthy = context->auth().hasOwner() ? std::nullopt : context->backup().latestHealthy();
            if (!healthy)
                return context;
            switch (askMissing(*healthy, parent, problem)) {
            case Missing::Restore: {
                const auto restored = context->restore(healthy->path);
                problem = restored.ok() ? QString() : errorText(restored.error());
                continue;
            }
            case Missing::StartNew:
                if (const auto kept = context->backup().setAsideDaily(); !kept.ok()) {
                    problem = errorText(kept.error());
                    continue;
                }
                return context;
            case Missing::Close:
                return nullptr;
            }
        }
        const auto error = opened.error();
        qWarning().noquote() << "Data toko tidak bisa dibuka:" << int(error.code) << error.detail;
        if (error.code != ErrorCode::DatabaseCorrupt) {
            Dialog dialog(parent, Startup::tr("Kasir Stok tidak bisa dibuka"));
            dialog.addText(errorText(error));
            dialog.addAction(Startup::tr("Coba lagi"));
            dialog.back()->setLabel(Startup::tr("Tutup aplikasi"));
            if (dialog.exec() != QDialog::Accepted)
                return nullptr;
            continue;
        }
        const Clock clock;
        const Volumes volumes;
        BackupService backup(dataDir, clock, volumes);
        const auto file = askBackup(backup, parent, problem);
        if (file.isEmpty())
            return nullptr;
        const auto restored = backup.restore(file);
        problem = restored.ok() ? QString() : errorText(restored.error());
    }
}

void backupWhenQuitting(AppContext &context, SingleInstance &instance, QWidget &window)
{
    // Bukan setelah exec(): waktu Windows dimatikan, prosesnya dihentikan begitu aboutToQuit selesai ditangani.
    QObject::connect(qApp, &QCoreApplication::aboutToQuit, &window, [&] {
        instance.release(); // aplikasinya sudah boleh dibuka lagi selagi cadangan terakhir ditulis
        // Kalau lama, misalnya karena flashdisknya lambat, Windows menunggu dan menampilkan alasan ini.
        const auto handle = reinterpret_cast<HWND>(window.internalWinId());
        const auto reason = Startup::tr("Sedang mencadangkan data toko");
        ShutdownBlockReasonCreate(handle, reinterpret_cast<const wchar_t *>(reason.utf16()));
        context.scheduler().onQuit();
        ShutdownBlockReasonDestroy(handle);
    });
}

} // namespace ks
