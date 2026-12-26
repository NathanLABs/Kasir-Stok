#pragma once

#include "core/money.h"

#include <vector>

namespace ks {

Rupiah lineTotal(Rupiah unitPrice, Milli qty, Rupiah step);

// jumlahnya sama persis dengan diskonnya
std::vector<Rupiah> allocateDiscount(Rupiah discount, const std::vector<Rupiah> &lines);

// kembalian sejuta lebih biasanya salah ketik
bool looksMistyped(Rupiah total, Rupiah tendered);

std::vector<Rupiah> quickCash(Rupiah total);

} // namespace ks
