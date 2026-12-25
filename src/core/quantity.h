#pragma once

#include "core/money.h"

namespace ks {

enum class SellKind { Count = 0, Weight = 1, Volume = 2 };

constexpr Milli kMaxQty = 999'999'000;

// hitungan harus bulat, timbangan dan takaran maksimal 3 angka di belakang koma
std::optional<Milli> parseQty(QStringView s, SellKind kind, bool allowZero = false);

QString formatQty(Milli q);

} // namespace ks
