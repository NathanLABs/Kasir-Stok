#pragma once

#include "core/money.h"

namespace ks {

// angka mentah dari sel Excel, misalnya "3.5E3" atau "3500.0000000000005"
std::optional<std::int64_t> wholeFromNumber(QStringView text);
std::optional<Milli> milliFromNumber(QStringView text);

} // namespace ks
