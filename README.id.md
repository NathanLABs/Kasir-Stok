# Kasir Stok

[English](README.md)

Aplikasi kasir dan stok untuk toko kelontong. Jalan di Windows tanpa internet, dan semua data disimpan di komputer toko.

Gratis untuk toko mana pun. Dibuat oleh Nathan William Tjang.

![Layar kasir dengan rak barang di kiri dan keranjang di kanan](docs/gambar/id/kasir.png)

Barang bisa dijual per biji, per kilo, atau per liter. Satu barang boleh punya beberapa satuan. Mi instan, misalnya, bisa dijual per bungkus atau per dus dan stoknya tetap satu.

## Isi versi 0.1

- Jualan dengan scan barcode, cari nama, atau klik barang. Ada barang timbangan, diskon, dan tahan transaksi.
- Tunai, QRIS, dan transfer. Kembaliannya dihitung sendiri.
- Struk 58 dan 80 mm, cetak ulang, dan PDF.
- Riwayat transaksi, dan pembatalan beserta alasannya. Stoknya kembali sendiri.
- Barang dengan kategori, kemasan, barcode, dan peringatan stok menipis.
- Barang masuk dengan modal rata-rata, koreksi beserta alasannya, dan riwayat semua perubahan.
- PIN untuk Pemilik dan Kasir. Hanya Pemilik yang bisa mengubah barang dan stok, membatalkan transaksi, dan membuka pengaturan.
- Cadangan setiap hari, juga ke flashdisk kalau dipilih.
- Bahasa Indonesia dan Inggris.

Kasbon, retur sebagian, tutup kasir, laporan, impor, dan ekspor direncanakan untuk 0.2. Kirim laporan ke Google Sheets direncanakan untuk 1.0.

![Lembar pembayaran dengan total, uang diterima, dan kembalian](docs/gambar/id/bayar.png)

## Memasang

Perlu Windows 10 (versi 1809 atau lebih baru) atau Windows 11, 64-bit. Tidak ada yang perlu dipasang lebih dulu.

1. Unduh `KasirStok-0.1.0-setup.exe` dari halaman [Releases](https://github.com/NathanLABs/Kasir-Stok/releases). Kalau belum ada, installernya bisa [dibuat sendiri](#membangun-sendiri).
2. Jalankan. Windows mungkin menampilkan "Windows melindungi PC Anda", karena installernya tidak ditandatangani dengan sertifikat berbayar. Pilih **Info selengkapnya**, lalu **Tetap jalankan**.
3. Buka Kasir Stok dan ikuti pengaturan awalnya: info toko, PIN Pemilik, dan kode pemulihan. Tulis kode pemulihannya di kertas. Kalau PIN Pemilik lupa, hanya kode itu yang bisa membuka aplikasinya lagi.

Aplikasinya dipasang untuk akun Windows yang sedang dipakai, jadi tidak perlu hak administrator. Memasang versi baru di atasnya tidak menghapus data.

## Memakai

1. Tambah barang lewat **Barang**. Scan barcode di sana, dan formulir barunya terbuka dengan barcode yang sudah terisi.
2. Isi jumlahnya lewat **Stok**, beserta harga belinya.
3. Jualan lewat **Kasir**. Scan atau klik barangnya, tekan F12, ketik uang yang diterima, lalu tekan Enter.
4. Transaksi yang salah dibatalkan lewat **Riwayat**. Perlu PIN Pemilik.

Kalau barangnya ada di rak tapi di aplikasi habis, Pemilik bisa menambah stoknya langsung di tengah jualan.

| Tombol | Fungsi |
|---|---|
| F1 | Daftar pintasan |
| F2 | Cari barang |
| F3 | Ubah banyaknya barang terakhir |
| F4 | Diskon |
| F6, F7 | Tahan transaksi, buka yang ditahan |
| F12 | Bayar |
| Ctrl+1, Ctrl+2, Ctrl+3 | Tunai, QRIS, transfer |
| Enter | Selesaikan pembayaran, atau mulai transaksi baru |
| Del | Hapus baris yang disorot |
| Esc | Kembali |

QRIS dan transfer dicatat manual. Aplikasi tidak terhubung ke bank mana pun, jadi pastikan uangnya sudah masuk sebelum menyelesaikan transaksi. Supaya kode QRIS tampil di layar pembayaran, taruh `qris.png` di `Dokumen\Kasir Stok\Preparation` sebelum pengaturan awal, atau pilih gambarnya nanti di Pengaturan.

Printer struknya harus sudah terpasang di Windows. Setelah itu pilih di **Pengaturan, Struk dan printer**, lalu cetak contohnya.

![Riwayat transaksi dengan pratinjau struk 58 mm](docs/gambar/id/riwayat.png)

![Daftar barang dengan formulir satu barang](docs/gambar/id/barang.png)

## Cadangan

Cadangan dibuat waktu aplikasi dibuka, waktu hari berganti, dan waktu aplikasi ditutup, termasuk kalau Windows langsung dimatikan. Setiap cadangan dibuka dan diperiksa dulu sebelum dianggap jadi. Tiga puluh yang terakhir disimpan di `%LOCALAPPDATA%\KasirStok\cadangan`.

Cadangan di komputer yang sama tidak menolong kalau komputernya rusak. Di **Pengaturan, Cadangan**, pilih juga flashdisk atau folder lain. Flashdisknya dikenali walau huruf drivenya berubah. Satu flashdisk boleh dipakai beberapa toko atau komputer: kalau foldernya sudah berisi cadangan lain, toko ini memakai subfolder sendiri.

Untuk memulihkan, buka **Pengaturan, Cadangan, Pilih cadangan**. Di komputer baru, pilih **Pulihkan dari cadangan** waktu pengaturan awal. Setelah dipulihkan, PIN yang berlaku adalah PIN di cadangan itu.

Kalau file datanya hilang atau rusak, aplikasi memberi tahu waktu dibuka dan menawarkan cadangan terakhir yang sehat.

Menghapus aplikasi tidak menghapus data toko. Datanya tetap ada di `%LOCALAPPDATA%\KasirStok`.

## Cara aplikasi menjaga datamu

- Penjualan dan perubahan stoknya disimpan dalam satu transaksi database, jadi tersimpan dua-duanya atau tidak sama sekali.
- Uang disimpan sebagai rupiah bulat, tidak pernah sebagai pecahan.
- Stok tidak bisa minus.
- Transaksi yang dibatalkan tetap ada di riwayat, stoknya kembali, dan tidak lagi dihitung sebagai omzet.
- Mengganti harga tidak mengubah transaksi lama.
- PIN disimpan sebagai hash dengan salt. PIN yang salah berkali-kali mengunci akun untuk sementara.

## Membangun sendiri

Perlu Windows 10 atau 11 64-bit dan:

- Visual Studio 2026 dengan "Desktop development with C++", yang sudah berisi CMake dan Ninja. Versi 2022 seharusnya bisa juga, tapi belum dicoba.
- Qt 6.12 untuk MSVC 2022 64-bit, beserta Qt SVG
- [Inno Setup 6](https://jrsoftware.org/isdl.php), hanya untuk membuat installer

Build dan jalankan semua tes:

```powershell
powershell -ExecutionPolicy Bypass -File tools/build.ps1 -Test
```

Programnya ada di `build/release/bin/KasirStok.exe`. Qt dicari di `C:\Qt\6.12.1\msvc2022_64`; kalau letaknya lain, isi variabel `KASIRSTOK_QT`.

Buat installernya, lalu pasang ke folder sementara dan coba:

```powershell
powershell -ExecutionPolicy Bypass -File installer/build-installer.ps1
```

```powershell
powershell -ExecutionPolicy Bypass -File installer/check-install.ps1
```

Supaya bisa menjalankan aplikasinya tanpa menyentuh data toko, arahkan dulu ke folder lain:

```powershell
$env:KASIRSTOK_DATA_DIR = "$env:TEMP\kasir-stok-demo"
```

Aturan uang, stok, pengguna, dan cadangan ada di `src/core` dan tidak mengenal layar. Layarnya ada di `src/app`. Tiap bagian punya tes sendiri di `tests`.

## Keterbatasan

- Dibuat untuk satu komputer. Tidak ada sinkronisasi antarperangkat.
- Data toko tersimpan per akun Windows. Kalau komputernya dipakai dengan dua akun, akun yang lain mulai dari toko kosong. Pakai akun yang sama setiap hari.
- Belum dicoba dengan printer thermal, scanner barcode, dan flashdisk sungguhan, juga belum di Windows 10. Kalau ada yang tidak cocok dengan alatmu, tolong [buat issue](https://github.com/NathanLABs/Kasir-Stok/issues) dan sebutkan modelnya. Langkah mencobanya ada di [docs/uji-manual-0.1.md](docs/uji-manual-0.1.md).
- Sebagian printer thermal tidak pernah melapor kalau kertasnya habis, jadi aplikasi tidak selalu tahu bahwa struknya tidak keluar.
- Kalau PIN Pemilik dan kode pemulihan sama-sama hilang, datanya tidak bisa dibuka lagi dari aplikasi.
- Databasenya tidak dienkripsi. Siapa pun yang bisa memakai akun Windows-mu bisa menyalin filenya.

## Lisensi

[MIT](LICENSE), hak cipta (c) 2026 Nathan William Tjang. Aplikasi ini memakai [Qt](https://www.qt.io) dengan lisensi LGPL dan huruf [Plus Jakarta Sans](https://github.com/tokotype/PlusJakartaSans) dengan lisensi [OFL](resources/fonts/OFL.txt). File Excel dan ODS dibungkus dengan [miniz](https://github.com/richgel999/miniz) (MIT).
