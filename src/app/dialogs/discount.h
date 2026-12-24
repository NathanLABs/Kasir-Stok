#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

struct DiscountChoice
{
    Rupiah amount = 0;
    std::optional<qint64> approvedBy;
};

// Diskon untuk satu transaksi. Di atas batas kasir, dialognya meminta PIN Pemilik.
std::optional<DiscountChoice> askDiscount(QWidget *parent, AppContext &context, Rupiah subtotal, Rupiah current);

} // namespace ks
