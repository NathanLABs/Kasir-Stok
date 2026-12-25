#include "core/costing.h"

namespace ks {

Rupiah averageCost(const StockState &s)
{
    return s.qty > 0 ? mulDivRound(s.value, 1000, s.qty) : s.lastUnitCost;
}

Rupiah takeStock(StockState &s, Milli qty)
{
    Q_ASSERT(qty > 0 && qty <= s.qty);
    s.lastUnitCost = averageCost(s);
    const Rupiah cost = qty == s.qty ? s.value : mulDivRound(s.value, qty, s.qty);
    s.qty -= qty;
    s.value -= cost;
    return cost;
}

void takeStockAt(StockState &s, Milli qty, Rupiah value)
{
    Q_ASSERT(qty > 0 && qty <= s.qty && value >= 0 && value <= s.value);
    s.qty -= qty;
    s.value -= value;
    s.lastUnitCost = averageCost(s);
}

void putStock(StockState &s, Milli qty, Rupiah value)
{
    Q_ASSERT(qty > 0 && value >= 0);
    s.qty += qty;
    s.value += value;
    s.lastUnitCost = averageCost(s);
    s.hasCost = true;
}

Rupiah valueOfIncrease(const StockState &s, Milli qty)
{
    return s.qty > 0 ? mulDivRound(s.value, qty, s.qty) : mulDivRound(s.lastUnitCost, qty, 1000);
}

} // namespace ks
