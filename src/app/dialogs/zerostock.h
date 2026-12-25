#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

bool addMissingStock(QWidget *parent, AppContext &context, const Item &item);

} // namespace ks
