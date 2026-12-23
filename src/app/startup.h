#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

// Buka data toko. Kalau rusak, tawarkan cadangan terakhir yang sehat. Kosong kalau pengguna memilih menutup aplikasi.
std::unique_ptr<AppContext> openWithRecovery(const QString &dataDir, QWidget *parent);

} // namespace ks
