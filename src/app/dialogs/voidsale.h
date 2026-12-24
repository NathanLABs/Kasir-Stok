#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

QString voidReasonText(VoidReason reason);

// Alasan, cara uang kembali, dan PIN Pemilik, lalu transaksinya dibatalkan. false: tidak jadi.
bool voidSaleDialog(QWidget *parent, AppContext &context, const Receipt &receipt);

} // namespace ks
