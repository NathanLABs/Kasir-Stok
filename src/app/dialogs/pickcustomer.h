#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

std::optional<Customer> pickCustomer(QWidget *parent, AppContext &context);

} // namespace ks
