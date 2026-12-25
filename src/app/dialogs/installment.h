#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

struct Installment
{
    Rupiah amount = 0;
    Rupiah left = 0; // sisa kasbonnya sekarang
};

// Terima cicilan dari satu pelanggan. Kosong kalau dibatalkan.
std::optional<Installment> receiveInstallment(QWidget *parent, AppContext &context, const Customer &customer);

} // namespace ks
