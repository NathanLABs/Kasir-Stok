#pragma once

#include "core/customers.h"
#include "core/sales.h"
#include "core/stock.h"

namespace ks {

// Alasan yang dipilih pengguna, menurut bahasa aplikasi.
QString voidReasonText(VoidReason reason);
QString returnReasonText(ReturnReason reason);
QString correctionReasonText(CorrectionReason reason);
QString moveReasonText(const StockMove &move); // "Struk 0047", "Barang masuk", atau "Koreksi: Rusak"

QString payMethodText(PayMethod method);
QString debtText(const DebtEntry &entry); // "Belanja 0045" atau "Cicilan tunai"
// Apa yang harus dilakukan dengan uangnya waktu barang kembali. customer hanya untuk penjualan kasbon.
QString refundText(const Refund &refund, const QString &customer);

} // namespace ks
