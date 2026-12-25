#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

// Cari dan pilih satu pelanggan, atau tambah yang baru. Kosong kalau dibatalkan.
std::optional<Customer> pickCustomer(QWidget *parent, AppContext &context);

} // namespace ks
