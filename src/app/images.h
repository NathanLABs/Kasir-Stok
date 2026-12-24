#pragma once

#include <QByteArray>
#include <QString>

namespace ks {

// Baca gambar PNG atau JPG, perkecil kalau sisinya lebih dari maxSide, dan kembalikan sebagai PNG.
// Kosong kalau bukan gambar.
QByteArray normalizedPng(const QString &file, int maxSide = 1000);

// Documents\Kasir Stok\Preparation: tempat pengguna menaruh qris.png dan logo.png.
QString preparationDir();
QString preparedImage(const QString &name); // lokasi name.png atau name.jpg di folder itu, atau kosong

} // namespace ks
