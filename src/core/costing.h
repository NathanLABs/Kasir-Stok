#pragma once

#include "core/money.h"

namespace ks {

// Stok dan nilainya. Modal rata-rata tidak disimpan, melainkan dihitung dari keduanya,
// sehingga tidak ada selisih pembulatan yang menumpuk.
struct StockState
{
    Milli qty = 0;
    Rupiah value = 0;
    Rupiah lastUnitCost = 0; // modal per satuan dasar sesaat sebelum stok habis
    bool hasCost = false;    // pernah punya modal

    bool operator==(const StockState &) const = default;
};

Rupiah averageCost(const StockState &s); // per satuan dasar

// Keluarkan stok (0 < qty <= s.qty) dan kembalikan modalnya. Mengambil semua stok mengeluarkan semua nilai.
Rupiah takeStock(StockState &s, Milli qty);

void putStock(StockState &s, Milli qty, Rupiah value);

// Nilai untuk stok yang bertambah tanpa pembelian, menurut modal rata-rata atau modal terakhir.
Rupiah valueOfIncrease(const StockState &s, Milli qty);

} // namespace ks
