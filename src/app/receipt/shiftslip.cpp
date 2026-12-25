#include "app/receipt/shiftslip.h"

#include "app/language.h"
#include "app/reasons.h"

#include <QCoreApplication>

namespace ks {

namespace {

struct SlipText
{
    Q_DECLARE_TR_FUNCTIONS(ShiftSlip)
};

QString when(const QDateTime &at)
{
    return uiShortDate(at.date()) + u' ' + uiTime(at);
}

} // namespace

ShiftSlip::ShiftSlip(const ShopInfo &shop, const Shift &shift, const QList<CashMove> &moves, const std::optional<ShiftTotals> &totals, int paperMm)
    : PaperPainter(SlipText::tr("Tutup kasir"), paperMm)
{
    centered(shop.name, kShop);
    centered(title(), kNormal);
    rule();
    pair(SlipText::tr("Dibuka %1").arg(when(shift.openedAt)), shift.openedBy);
    if (shift.closedAt)
        pair(SlipText::tr("Ditutup %1").arg(when(*shift.closedAt)), shift.closedBy);
    rule();
    pair(SlipText::tr("Modal awal"), formatRupiah(shift.opening));
    if (totals) {
        pair(SlipText::tr("Penjualan tunai"), formatRupiah(totals->sales));
        if (totals->installments > 0)
            pair(SlipText::tr("Cicilan tunai"), formatRupiah(totals->installments));
        if (totals->refunds > 0)
            pair(SlipText::tr("Uang dikembalikan"), formatRupiah(-totals->refunds));
    }
    for (const auto &move : moves)
        pair(move.note, formatRupiah(move.amount));
    rule();
    pair(SlipText::tr("Seharusnya"), formatRupiah(shift.expected));
    pair(SlipText::tr("Hasil hitungan"), formatRupiah(shift.counted));
    const auto [label, amount] = differenceText(shift.difference());
    pair(label, amount, kTotal);
    if (shift.counts > 1)
        pair(countedText(shift.counts), {});
    if (!shift.note.isEmpty())
        pair(SlipText::tr("Catatan: %1").arg(shift.note), {});
    finish();
}

} // namespace ks
