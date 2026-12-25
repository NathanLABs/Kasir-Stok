#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

// Pemilik menulis kasbon yang sebenarnya beserta alasannya; Kasir perlu PIN Pemilik. Benar kalau tersimpan.
bool correctDebtDialog(QWidget *parent, AppContext &context, const Customer &customer);

} // namespace ks
