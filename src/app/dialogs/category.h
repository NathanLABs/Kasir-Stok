#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

// Menambah, mengganti nama dan warna, atau menghapus kategori. true kalau ada yang berubah.
bool editCategories(QWidget *parent, AppContext &context);

} // namespace ks
