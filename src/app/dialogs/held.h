#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

// Nama untuk keranjang yang ditahan; boleh kosong. Tidak ada nilainya kalau tidak jadi ditahan.
std::optional<QString> askHoldLabel(QWidget *parent, const QString &previous = {});

// Daftar keranjang yang ditahan. Mengembalikan token yang ingin dibuka lagi.
std::optional<QString> chooseHeld(QWidget *parent, AppContext &context);

} // namespace ks
