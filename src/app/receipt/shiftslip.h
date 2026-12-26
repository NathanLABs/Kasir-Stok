#pragma once

#include "app/receipt/paperpainter.h"
#include "core/settings.h"
#include "core/shifts.h"

namespace ks {

class ShiftSlip : public PaperPainter
{
public:
    // totals hanya untuk Pemilik
    ShiftSlip(const ShopInfo &shop, const Shift &shift, const QList<CashMove> &moves, const std::optional<ShiftTotals> &totals, int paperMm);
};

} // namespace ks
