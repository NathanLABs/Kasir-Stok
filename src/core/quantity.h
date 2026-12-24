#pragma once

#include "core/money.h"

namespace ks {

enum class SellKind { Count = 0, Weight = 1, Volume = 2 }; // Hitungan, Timbangan, Takaran

constexpr Milli kMaxQty = 999'999'000;

// Hitungan hanya menerima bilangan utuh tanpa pemisah. Timbangan dan Takaran menerima titik
// atau koma sebagai koma desimal, paling banyak tiga angka: "0.5" dan "0,5" sama-sama setengah.
// Nol hanya sah kalau allowZero, misalnya untuk stok yang memang habis.
std::optional<Milli> parseQty(QStringView s, SellKind kind, bool allowZero = false);

QString formatQty(Milli q); // 500 menjadi "0,5"

} // namespace ks
