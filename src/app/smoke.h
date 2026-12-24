#pragma once

#include <QString>

namespace ks {

// KasirStok.exe --smoke: mencoba aplikasi yang sudah terpasang dari pengaturan awal sampai struknya tersimpan.
// Hanya berjalan di folder data yang kosong, supaya data toko tidak pernah tersentuh. Mengembalikan 0 kalau berhasil;
// catatannya ada di smoke.txt.
int runSmoke(const QString &dataDir);

} // namespace ks
