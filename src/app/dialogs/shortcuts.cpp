#include "app/dialogs/shortcuts.h"

#include "app/ui/dialog.h"

#include <QCoreApplication>
#include <QGridLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class ShortcutsDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(ShortcutsDialog)
public:
    explicit ShortcutsDialog(QWidget *parent) : Dialog(parent, tr("Pintasan")), m_grid(new QGridLayout)
    {
        m_grid->setHorizontalSpacing(16);
        m_grid->setVerticalSpacing(8);
        m_grid->setColumnStretch(1, 1);
        add({u"F1"_s}, tr("Daftar pintasan"));
        add({u"F2"_s}, tr("Cari barang"));
        add({u"F3"_s}, tr("Ubah banyaknya barang terakhir"));
        add({u"F4"_s}, tr("Diskon"));
        add({u"F6"_s}, tr("Tahan transaksi"));
        add({u"F7"_s}, tr("Buka transaksi yang ditahan"));
        add({u"F12"_s}, tr("Bayar"));
        add({u"Ctrl+1"_s, u"Ctrl+2"_s, u"Ctrl+3"_s, u"Ctrl+4"_s}, tr("Pilih cara bayar"));
        add({u"Enter"_s}, tr("Selesaikan pembayaran, atau mulai transaksi baru"));
        add({u"Del"_s}, tr("Hapus baris yang disorot"));
        add({u"Esc"_s}, tr("Kembali"));
        addLayout(m_grid);
    }

private:
    void add(const QStringList &keys, const QString &what)
    {
        const int row = m_grid->rowCount();
        auto *caps = new QHBoxLayout;
        caps->setSpacing(4);
        for (const auto &key : keys)
            caps->addWidget(new KeyCap(key));
        caps->addStretch();
        auto *label = makeLabel(what);
        label->setWordWrap(true);
        m_grid->addLayout(caps, row, 0);
        m_grid->addWidget(label, row, 1);
    }

    QGridLayout *m_grid;
};

} // namespace

void showShortcuts(QWidget *parent)
{
    ShortcutsDialog(parent).exec();
}

} // namespace ks
