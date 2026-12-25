#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

// Isi nama dan telepon pelanggan. draft.id nol: pelanggan baru, namanya boleh sudah terisi. Kosong kalau dibatalkan.
std::optional<Customer> editCustomer(QWidget *parent, AppContext &context, const Customer &draft = {});

} // namespace ks
