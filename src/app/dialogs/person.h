#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

std::optional<QString> addCashierDialog(QWidget *parent, AppContext &context); // nama kasir yang baru
bool changePinDialog(QWidget *parent, AppContext &context, const User &user);  // Pemilik mengetik PIN lamanya dulu

} // namespace ks
