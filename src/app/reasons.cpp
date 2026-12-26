#include "app/reasons.h"

#include <QCoreApplication>

namespace ks {

namespace {

struct VoidText
{
    Q_DECLARE_TR_FUNCTIONS(VoidReason)
};

struct ReturnText
{
    Q_DECLARE_TR_FUNCTIONS(ReturnReason)
};

struct CashText
{
    Q_DECLARE_TR_FUNCTIONS(CashDifference)
};

struct MoveText
{
    Q_DECLARE_TR_FUNCTIONS(StockMove)
};

struct MoneyText
{
    Q_DECLARE_TR_FUNCTIONS(Money)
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

QString returnReasonText(ReturnReason reason)
{
    switch (reason) {
    case ReturnReason::Damaged:
        return ReturnText::tr("Rusak atau kedaluwarsa");
    case ReturnReason::WrongItem:
        return ReturnText::tr("Salah barang");
    case ReturnReason::ChangedMind:
        return ReturnText::tr("Pembeli berubah pikiran");
    case ReturnReason::Other:
        return ReturnText::tr("Alasan lain");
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
    const auto number = receiptNumber(move.saleNumber.value_or(0), move.saleDay, move.at.date());
    switch (move.kind) {
    case MoveKind::In:
        return move.note.isEmpty() ? MoveText::tr("Barang masuk") : move.note;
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

QString debtText(const DebtEntry &entry)
{
    const auto number = entry.saleNumber ? receiptNumber(*entry.saleNumber, QDate::fromString(entry.saleDay, Qt::ISODate), entry.at.date()) : QString();
    switch (entry.kind) {
    case DebtKind::Sale:
        return MoneyText::tr("Belanja %1").arg(number);
    case DebtKind::Installment:
        return entry.method == PayMethod::Qris   ? MoneyText::tr("Cicilan QRIS")
            : entry.method == PayMethod::Transfer ? MoneyText::tr("Cicilan transfer")
                                                  : MoneyText::tr("Cicilan tunai");
    case DebtKind::Void:
        return MoneyText::tr("Batal %1").arg(number);
    case DebtKind::Return:
        return MoneyText::tr("Retur %1").arg(number);
    case DebtKind::Refund:
        return MoneyText::tr("Cicilan dikembalikan");
    case DebtKind::Correction:
        return entry.saleNumber ? MoneyText::tr("Koreksi %1 dihitung lagi").arg(number) : MoneyText::tr("Koreksi");
    }
    return {};
}

std::pair<QString, QString> differenceText(Rupiah difference)
{
    if (difference == 0)
        return {CashText::tr("Selisih"), CashText::tr("Pas")};
    return {difference < 0 ? CashText::tr("Kurang") : CashText::tr("Lebih"), formatRupiah(qAbs(difference))};
}

QString countedText(int counts)
{
    return CashText::tr("Dihitung %n kali", nullptr, counts);
}

QString refundText(const Refund &refund, const QString &customer)
{
    QStringList sentences;
    if (refund.debt > 0)
        sentences << MoneyText::tr("Kasbon %1 berkurang %2.").arg(customer, formatRupiah(refund.debt, true));
    if (refund.cash > 0)
        sentences << MoneyText::tr("Kembalikan uang tunai %1 ke pembeli.").arg(formatRupiah(refund.cash, true));
    else if (refund.transfer > 0)
        sentences << MoneyText::tr("Kembalikan %1 ke pembeli lewat transfer.").arg(formatRupiah(refund.transfer, true));
    else
        sentences << MoneyText::tr("Tidak ada uang yang perlu dikembalikan.");
    return sentences.join(QLatin1Char(' '));
}

QString forgivenText(const Refund &refund)
{
    // diikhlaskan atau salah catat, hanya Pemilik yang tahu
    return MoneyText::tr("%1 tidak ikut dikembalikan karena kasbonnya pernah dikoreksi. Kalau sebenarnya sudah dibayar, serahkan uangnya dan catat sebagai Uang keluar di Tutup kasir.")
        .arg(formatRupiah(refund.forgiven, true));
}

QString moneyBackText(const MoneyBack &back)
{
    if (back.cash > 0)
        return MoneyText::tr("Uang %1 dikembalikan tunai.").arg(formatRupiah(back.cash, true));
    if (back.transfer > 0)
        return MoneyText::tr("Uang %1 dikembalikan lewat transfer.").arg(formatRupiah(back.transfer, true));
    return MoneyText::tr("Tidak ada uang yang dikembalikan.");
}

} // namespace ks
