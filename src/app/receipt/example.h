#pragma once

#include "core/sales.h"

namespace ks {

// Struk contoh dengan info toko yang tersimpan, untuk pratinjau dan mencoba printer. Bukan transaksi: saleId-nya 0.
Receipt exampleReceipt(const Settings &settings, const QDateTime &at, const QString &cashier);

} // namespace ks
