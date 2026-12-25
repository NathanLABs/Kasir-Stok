#include "app/dialogs/restorebackup.h"

#include "app/language.h"
#include "app/ui/dialog.h"

#include <QApplication>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class RestoreDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(RestoreDialog)
public:
    RestoreDialog(QWidget *parent, AppContext &context, const BackupInfo &info)
        : Dialog(parent, tr("Pulihkan data dari cadangan ini?")), m_context(context), m_info(info), m_pin(new PinEdit)
    {
        auto *box = makePanel("quiet");
        auto *summary = makeLabel(backupSummary(info));
        summary->setWordWrap(true);
        auto *inside = new QVBoxLayout(box);
        inside->setContentsMargins(16, 12, 16, 12);
        inside->addWidget(summary);
        addWidget(box);
        addText(tr("Semua data sekarang diganti dengan isi cadangan. Data sekarang dicadangkan dulu, jadi masih bisa dikembalikan."));
        addText(pinNotice());
        m_pin->setObjectName(u"restore.pin"_s);
        addWidget(new Field(tr("PIN Pemilik"), m_pin));
        addAction(tr("Pulihkan data"), Button::Kind::DangerFill);
        m_pin->setFocus();
    }

    static QString pinNotice() { return tr("PIN yang berlaku nanti adalah PIN di cadangan ini."); }
    static QString summaryOf(const BackupInfo &info)
    {
        const auto last = info.lastSale ? tr("Transaksi terakhir: %1 pukul %2").arg(uiDate(info.lastSale->date()), uiTime(*info.lastSale))
                                        : tr("Belum ada transaksi");
        return (info.shopName.isEmpty() ? QString() : info.shopName + u'\n') + tr("Dibuat %1 pukul %2").arg(uiDate(info.madeAt.date()), uiTime(info.madeAt)) + u'\n'
            + tr("%n barang", nullptr, info.itemCount) + u'\n' + last;
    }

protected:
    void submit() override
    {
        const auto owner = m_context.auth().verifyOwner(m_pin->text());
        if (!owner.ok()) {
            setError(errorText(owner.error()));
            m_pin->selectAll();
            m_pin->setFocus();
            return;
        }
        QApplication::setOverrideCursor(Qt::WaitCursor);
        const auto restored = m_context.restore(m_info.path);
        QApplication::restoreOverrideCursor();
        if (restored.ok())
            accept();
        else if (m_context.isOpen())
            setError(errorText(restored.error()));
        else
            reject();
    }

private:
    AppContext &m_context;
    const BackupInfo m_info;
    PinEdit *m_pin;
};

} // namespace

QString backupSummary(const BackupInfo &info)
{
    return RestoreDialog::summaryOf(info);
}

bool restoreBackupDialog(QWidget *parent, AppContext &context, const BackupInfo &info)
{
    if (RestoreDialog(parent, context, info).exec() == QDialog::Accepted)
        return true;
    if (!context.isOpen())
        closeAfterLostData(parent);
    return false;
}

void closeAfterLostData(QWidget *parent)
{
    {
        Dialog dialog(parent, QCoreApplication::translate("RestoreDialog", "Data toko tidak bisa dibuka"));
        dialog.addText(QCoreApplication::translate("RestoreDialog", "File datanya sedang dipakai program lain, jadi belum bisa dibuka. "
                                                                    "Data tokomu tetap ada di komputer ini. Buka lagi Kasir Stok untuk melihat hasilnya."));
        dialog.back()->setLabel(QCoreApplication::translate("RestoreDialog", "Tutup aplikasi"));
        dialog.exec();
    }
    parent->window()->close();
}

} // namespace ks
