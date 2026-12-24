#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

// Barang tercatat habis padahal masih ada di rak. Stoknya ditambah dengan izin Pemilik dan tercatat sebagai koreksi.
// Benar kalau stoknya sudah ditambah.
bool addMissingStock(QWidget *parent, AppContext &context, const Item &item);

} // namespace ks
