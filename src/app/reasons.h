#pragma once

#include "core/sales.h"
#include "core/stock.h"

namespace ks {

// Alasan yang dipilih pengguna, menurut bahasa aplikasi.
QString voidReasonText(VoidReason reason);
QString correctionReasonText(CorrectionReason reason);
QString moveReasonText(const StockMove &move); // "Struk 0047", "Barang masuk", atau "Koreksi: Rusak"

} // namespace ks
