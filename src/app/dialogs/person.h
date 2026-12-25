#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

std::optional<QString> addCashierDialog(QWidget *parent, AppContext &context);
bool changePinDialog(QWidget *parent, AppContext &context, const User &user);

} // namespace ks
