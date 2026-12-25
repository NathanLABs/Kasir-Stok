#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

// false = dilewati
bool openShiftDialog(QWidget *parent, AppContext &context);

} // namespace ks
