#include "app/reasons.h"

#include <QCoreApplication>

namespace ks {

namespace {

struct VoidText
{
    Q_DECLARE_TR_FUNCTIONS(VoidReason)
};

struct MoveText
{
    Q_DECLARE_TR_FUNCTIONS(StockMove)
};

} // namespace

QString voidReasonText(VoidReason reason)
{
    switch (reason) {
    case VoidReason::WrongItem:
        return VoidText::tr("Salah barang");
    case VoidReason::CustomerCancelled:
        return VoidText::tr("Pembeli tidak jadi");
    case VoidReason::WrongMethod:
        return VoidText::tr("Salah cara bayar");
    case VoidReason::Other:
        return VoidText::tr("Alasan lain");
    }
    return {};
}

QString correctionReasonText(CorrectionReason reason)
{
    switch (reason) {
    case CorrectionReason::Damaged:
        return MoveText::tr("Rusak");
    case CorrectionReason::Lost:
        return MoveText::tr("Hilang");
    case CorrectionReason::Expired:
        return MoveText::tr("Kedaluwarsa");
    case CorrectionReason::Miscount:
        return MoveText::tr("Salah hitung");
    case CorrectionReason::OwnUse:
        return MoveText::tr("Dipakai sendiri");
    case CorrectionReason::Other:
        return MoveText::tr("Lainnya");
    }
    return {};
}

QString moveReasonText(const StockMove &move)
{
    const auto number = receiptNumber(move.saleNumber.value_or(0));
    switch (move.kind) {
    case MoveKind::In:
        return MoveText::tr("Barang masuk");
    case MoveKind::Sale:
        return MoveText::tr("Struk %1").arg(number);
    case MoveKind::Void:
        return MoveText::tr("Struk %1 dibatalkan").arg(number);
    case MoveKind::Return:
        return MoveText::tr("Retur struk %1").arg(number);
    case MoveKind::Correction:
        break;
    }
    const auto reason = move.reason.value_or(CorrectionReason::Other);
    return MoveText::tr("Koreksi: %1").arg(reason == CorrectionReason::Other && !move.note.isEmpty() ? move.note : correctionReasonText(reason));
}

} // namespace ks
