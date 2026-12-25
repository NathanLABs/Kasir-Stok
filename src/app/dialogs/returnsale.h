#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

// kosong kalau batal
std::optional<Refund> returnSaleDialog(QWidget *parent, AppContext &context, const Receipt &receipt);

} // namespace ks
