#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

QString backupSummary(const BackupInfo &info); // kapan dibuat, jumlah barang, dan transaksi terakhirnya

// Meminta PIN Pemilik lalu mengganti semua data. true: berhasil, dan semua orang harus masuk lagi.
bool restoreBackupDialog(QWidget *parent, AppContext &context, const BackupInfo &info);

// Pemulihannya gagal dan datanya tidak bisa dibuka lagi: beri tahu, lalu tutup jendelanya. Data semula dikembalikan
// waktu aplikasi dibuka berikutnya.
void closeAfterLostData(QWidget *parent);

} // namespace ks
