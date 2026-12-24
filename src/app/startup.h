#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

class SingleInstance;

// Buka data toko. Kalau rusak, tawarkan cadangan terakhir yang sehat. Kosong kalau pengguna memilih menutup aplikasi.
std::unique_ptr<AppContext> openWithRecovery(const QString &dataDir, QWidget *parent);

// Cadangan terakhir, waktu aplikasinya ditutup dan juga waktu Windows dimatikan selagi aplikasinya masih terbuka.
void backupWhenQuitting(AppContext &context, SingleInstance &instance, QWidget &window);

} // namespace ks
