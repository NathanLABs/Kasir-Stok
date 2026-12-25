#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

bool correctDebtDialog(QWidget *parent, AppContext &context, const Customer &customer);

} // namespace ks
