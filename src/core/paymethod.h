#pragma once

#include <QString>

namespace ks {

// nomornya tersimpan di database, jangan diubah
enum class PayMethod { Cash = 0, Qris = 1, Transfer = 2, Debt = 3 };

QString payMethodText(PayMethod method);

} // namespace ks
