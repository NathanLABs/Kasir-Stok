#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

// similar: pelanggan yang namanya mirip, biar tidak didaftarkan dua kali
std::optional<Customer> editCustomer(QWidget *parent, AppContext &context, const Customer &draft = {}, const QStringList &similar = {});

} // namespace ks
