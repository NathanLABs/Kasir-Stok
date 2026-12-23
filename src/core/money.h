#pragma once

#include <QString>
#include <QStringView>

#include <cstdint>
#include <optional>

namespace ks {

using Rupiah = std::int64_t;
using Milli = std::int64_t; // seperseribu satuan dasar: 1 pcs = 1000, 0,5 kg = 500

struct Division
{
    std::int64_t quotient;
    std::int64_t remainder;
};

// (a * b) / c dibulatkan ke bawah beserta sisanya, dengan perantara 128-bit. a dan b >= 0, c > 0.
Division mulDiv(std::int64_t a, std::int64_t b, std::int64_t c);

// Sama, tetapi dibulatkan setengah ke atas.
std::int64_t mulDivRound(std::int64_t a, std::int64_t b, std::int64_t c);

// Bulatkan ke kelipatan step terdekat. Kalau hasilnya nol, angka semula yang dipakai.
Rupiah roundToStep(Rupiah v, Rupiah step);

// 125000 menjadi "125.000", atau "Rp125.000" dengan prefix.
QString formatRupiah(Rupiah v, bool prefix = false);

// Membaca "3500", "3.500", "3,500", dan "Rp 3.500". Kosong kalau bukan uang yang sah.
std::optional<Rupiah> parseRupiah(QStringView s);

} // namespace ks
