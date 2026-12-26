#pragma once

#include "core/money.h"

namespace ks {

// modal rata-rata dihitung dari sini, tidak disimpan
struct StockState
{
    Milli qty = 0;
    Rupiah value = 0;
    Rupiah lastUnitCost = 0;
    bool hasCost = false;

    bool operator==(const StockState &) const = default;
};

Rupiah averageCost(const StockState &s);

Rupiah takeStock(StockState &s, Milli qty);

void takeStockAt(StockState &s, Milli qty, Rupiah value);

void putStock(StockState &s, Milli qty, Rupiah value);

Rupiah valueOfIncrease(const StockState &s, Milli qty);

} // namespace ks
