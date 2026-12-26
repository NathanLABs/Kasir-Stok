#include "app/dialogs/confirm.h"

#include <QCoreApplication>

namespace ks {

bool confirm(QWidget *parent, const QString &title, const QString &text, const QString &action, Button::Kind kind)
{
    Dialog dialog(parent, title);
    if (!text.isEmpty())
        dialog.addText(text);
    dialog.addAction(action, kind);
    dialog.preferBack();
    return dialog.exec() == QDialog::Accepted;
}

QString clockTitle()
{
    return QCoreApplication::translate("ClockCheck", "Jam komputer mundur");
}

QString clockReason()
{
    return QCoreApplication::translate("ClockCheck", "Jam komputer lebih lambat dari transaksi terakhir. Betulkan jam Windows dulu, supaya tanggal di struk dan"
                                                     " laporan benar. Pemilik bisa tetap menyimpan dengan jam sekarang.");
}

bool confirmClock(QWidget *parent)
{
    return confirm(parent, clockTitle(), clockReason(), QCoreApplication::translate("ClockCheck", "Tetap simpan"));
}

bool confirmCost(QWidget *parent, const Item &item, Rupiah unitCost)
{
    const auto &base = item.base();
    return unitCost <= base.price
        || confirm(parent, QCoreApplication::translate("CostCheck", "Harga modal di atas harga jual"),
                   QCoreApplication::translate("CostCheck", "Modalnya %1 per %2, tapi dijual %3. Cek lagi angkanya.")
                       .arg(formatRupiah(unitCost), base.name, formatRupiah(base.price)),
                   QCoreApplication::translate("CostCheck", "Tetap simpan"));
}

} // namespace ks
