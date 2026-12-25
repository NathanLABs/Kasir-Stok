#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

bool voidSaleDialog(QWidget *parent, AppContext &context, const Receipt &receipt);

} // namespace ks
