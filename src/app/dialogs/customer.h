#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

std::optional<Customer> editCustomer(QWidget *parent, AppContext &context, const Customer &draft = {});

} // namespace ks
