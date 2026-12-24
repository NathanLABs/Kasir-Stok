#pragma once

#include "core/money.h"

#include <vector>

namespace ks {

// Harga satuan x banyaknya, dibulatkan ke kelipatan step (0: tanpa pembulatan).
// Kalau hasilnya menjadi nol, dipakai harga sebelum dibulatkan.
Rupiah lineTotal(Rupiah unitPrice, Milli qty, Rupiah step);

// Bagi diskon ke tiap baris sebanding harganya. Jumlahnya selalu tepat sama dengan diskonnya.
std::vector<Rupiah> allocateDiscount(Rupiah discount, const std::vector<Rupiah> &lines);

// Kembalian sejuta atau lebih, dan tidak lebih kecil dari belanjanya, hampir pasti salah ketik atau barcode yang
// masuk ke isian uang. Belanja 8,9 juta yang dibayar 10 juta tetap wajar.
bool looksMistyped(Rupiah total, Rupiah tendered);

// Pilihan uang di atas total: kelipatan 10.000, 50.000, dan 100.000 berikutnya, tanpa angka kembar.
std::vector<Rupiah> quickCash(Rupiah total);

} // namespace ks
