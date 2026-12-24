# Kasir Stok

[English](README.md)

Aplikasi kasir dan stok untuk toko kelontong. Jalan di Windows tanpa internet, dan semua data disimpan di komputer toko.

Gratis untuk toko mana pun. Dibuat oleh Nathan William Tjang.

![Layar kasir dengan rak barang di kiri dan keranjang di kanan](docs/gambar/kasir.png)

Barang bisa dijual per biji, per kilo, atau per liter. Satu barang boleh punya beberapa satuan. Mi instan, misalnya, bisa dijual per bungkus atau per dus dan stoknya tetap satu.

![Lembar pembayaran dengan total, uang diterima, dan kembalian](docs/gambar/bayar.png)

## Sudah sampai mana

Versi 0.1 belum selesai, jadi belum ada installer yang bisa diunduh. Keadaannya sekarang:

| Bagian | Keadaan |
|---|---|
| Pengaturan awal, masuk dengan PIN untuk Pemilik dan Kasir | Jalan |
| Jualan: rak barang, pencarian, barang timbangan, diskon, tahan transaksi | Jalan |
| Bayar tunai, QRIS, atau transfer | Jalan |
| Scanner barcode USB dan pintasan keyboard | Jalan, belum dicoba dengan scanner asli |
| Struk 58 atau 80 mm, cetak ulang, PDF | Jalan, belum dicoba dengan printer thermal asli |
| Riwayat dan pembatalan, Barang, barang masuk dan koreksi stok | Jalan |
| Pengaturan, cadangan otomatis tiap hari | Sedang dikerjakan |
| Terjemahan bahasa Inggris | Sedang dikerjakan |
| Installer | Sedang dikerjakan |
| Kasbon, retur sebagian, tutup kasir, laporan, impor, ekspor | Rencana 0.2 |
| Kirim laporan ke Google Sheets | Rencana 1.0 |

## Cara aplikasi menjaga datamu

- Penjualan dan perubahan stoknya disimpan dalam satu transaksi database, jadi tersimpan dua-duanya atau tidak sama sekali.
- Uang disimpan sebagai rupiah bulat, tidak pernah sebagai pecahan.
- Stok tidak bisa minus.
- Transaksi yang dibatalkan tetap ada di riwayat, stoknya kembali, dan tidak lagi dihitung sebagai omzet.
- PIN disimpan sebagai hash dengan salt. PIN yang salah berkali-kali mengunci akun untuk sementara.
- Datanya ada di `%LOCALAPPDATA%\KasirStok`, terpisah dari programnya.

QRIS dan transfer dicatat manual. Aplikasi tidak terhubung ke bank mana pun, jadi pastikan uangnya sudah masuk sebelum menyelesaikan transaksi.

## Membangun sendiri

Perlu Windows 10 atau 11 (64-bit) dan:

- Visual Studio 2026 dengan "Desktop development with C++", yang sudah berisi CMake dan Ninja. Versi 2022 seharusnya bisa juga, tapi belum dicoba.
- Qt 6.12 untuk MSVC 2022 64-bit, beserta Qt SVG

Build dan jalankan semua tes:

```powershell
powershell -ExecutionPolicy Bypass -File tools/build.ps1 -Test
```

Programnya ada di `build/release/bin/KasirStok.exe`. Qt dicari di `C:\Qt\6.12.1\msvc2022_64`; kalau letaknya lain, isi variabel `KASIRSTOK_QT`.

Supaya bisa mencoba tanpa menyentuh data toko, arahkan dulu ke folder lain:

```powershell
$env:KASIRSTOK_DATA_DIR = "$env:TEMP\kasir-stok-demo"
```

Aturan uang, stok, pengguna, dan cadangan ada di `src/core` dan tidak mengenal layar. Layarnya ada di `src/app`. Tiap bagian punya tes sendiri di `tests`.

## Keterbatasan

- Dibuat untuk satu komputer. Tidak ada sinkronisasi antarperangkat.
- Belum dicoba dengan printer thermal, scanner barcode, dan flashdisk sungguhan.
- Kalau PIN Pemilik dan kode pemulihan sama-sama hilang, datanya tidak bisa dibuka lagi dari aplikasi.

## Lisensi

[MIT](LICENSE), hak cipta (c) 2026 Nathan William Tjang. Aplikasi ini memakai [Qt](https://www.qt.io) dengan lisensi LGPL dan huruf [Plus Jakarta Sans](https://github.com/tokotype/PlusJakartaSans) dengan lisensi [OFL](resources/fonts/OFL.txt).
