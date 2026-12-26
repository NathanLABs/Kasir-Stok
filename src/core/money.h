#pragma once

#include <QString>
#include <QStringView>

#include <cstdint>
#include <optional>

namespace ks {

using Rupiah = std::int64_t;
using Milli = std::int64_t; // 1 pcs = 1000, 0,5 kg = 500

struct Division
{
    std::int64_t quotient;
    std::int64_t remainder;
};

// lewat 128-bit supaya tidak overflow
Division mulDiv(std::int64_t a, std::int64_t b, std::int64_t c);

std::int64_t mulDivRound(std::int64_t a, std::int64_t b, std::int64_t c);

// kalau jadinya nol, pakai angka semula
Rupiah roundToStep(Rupiah v, Rupiah step);

QString formatRupiah(Rupiah v, bool prefix = false);

std::optional<Rupiah> parseRupiah(QStringView s);

} // namespace ks
