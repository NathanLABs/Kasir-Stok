# Kasir Stok

[English](README.md)

Aplikasi kasir dan stok untuk toko kelontong. Jalan di Windows tanpa internet, dan semua data disimpan di komputer toko. Kalau mau dilihat dari HP, laporannya bisa dikirim ke Google Sheets.

Gratis untuk toko mana pun. Dibuat oleh Nathan William Tjang.

[Unduh versi terbaru](https://github.com/NathanLABs/Kasir-Stok/releases/latest) untuk Windows 10 dan 11.

![Layar kasir dengan rak barang di kiri dan keranjang di kanan](docs/gambar/id/kasir.png)

Barang bisa dijual per biji, per kilo, atau per liter. Satu barang boleh punya beberapa satuan. Mi instan, misalnya, bisa dijual per bungkus atau per dus dan stoknya tetap satu.

## Isinya

- Jualan dengan scan barcode, cari nama, atau klik barang. Ada barang timbangan, diskon, dan tahan transaksi.
- Tunai, QRIS, transfer, dan kasbon. Kembaliannya dihitung sendiri.
- Struk 58 dan 80 mm, cetak ulang, dan PDF.
- Riwayat transaksi, retur sebagian, dan pembatalan beserta alasannya. Stoknya kembali sendiri.
- Kasbon per pelanggan yang bisa dicicil.
- Tutup kasir: uang di laci dihitung dulu, baru selisihnya kelihatan.
- Laporan omzet, laba kotor, cara bayar, dan barang terlaris.
- Ekspor ke PDF, Excel, CSV, ODS, HTML, dan Google Sheets. Impor barang dari Excel atau CSV.
- Barang dengan kategori, kemasan, barcode, dan peringatan stok menipis.
- Barang masuk dengan modal rata-rata, koreksi beserta alasannya, dan riwayat semua perubahan.
- PIN untuk Pemilik dan Kasir. Hanya Pemilik yang bisa mengubah barang dan stok, membatalkan transaksi, melihat laporan, dan membuka pengaturan.
- Cadangan setiap hari, juga ke flashdisk kalau dipilih.
- Bahasa Indonesia dan Inggris.

![Lembar pembayaran dengan total, uang diterima, dan kembalian](docs/gambar/id/bayar.png)

## Yang baru di 1.0

- Laporan bisa dikirim ke Google Sheets lewat tombol Ekspor, lalu dibuka dari HP.
- Kirim otomatis setiap Tutup kasir, satu file untuk tiap bulan.
- Kalau internetnya putus, jualan tetap jalan dan laporannya dikirim nanti.

Rinciannya ada di [catatan rilis 1.0.0](https://github.com/NathanLABs/Kasir-Stok/releases/tag/v1.0.0).

## Memasang

Perlu Windows 10 (versi 1809 atau lebih baru) atau Windows 11, 64-bit. Tidak ada yang perlu dipasang lebih dulu.

1. Unduh `KasirStok-1.0.0-setup.exe` dari [halaman rilis terbaru](https://github.com/NathanLABs/Kasir-Stok/releases/latest).
2. Jalankan. Windows mungkin menampilkan "Windows melindungi PC Anda", karena installernya tidak ditandatangani dengan sertifikat berbayar. Pilih **Info selengkapnya**, lalu **Tetap jalankan**.
3. Buka Kasir Stok dan ikuti pengaturan awalnya: info toko, PIN Pemilik, dan kode pemulihan. Tulis kode pemulihannya di kertas. Kalau PIN Pemilik lupa, hanya kode itu yang bisa membuka aplikasinya lagi.

Aplikasinya dipasang untuk akun Windows yang sedang dipakai, jadi tidak perlu hak administrator. Memasang versi baru di atasnya tidak menghapus data.

Sudah memakai versi sebelumnya? Pasang saja di atasnya. Data dari 0.1 dicadangkan dulu, lalu dibuka sendiri. Setelah itu datanya tidak bisa dibuka lagi dengan 0.1.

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
| Ctrl+1, Ctrl+2, Ctrl+3, Ctrl+4 | Tunai, QRIS, transfer, kasbon |
| Enter | Selesaikan pembayaran, atau mulai transaksi baru |
| Del | Hapus baris yang disorot |
| Esc | Kembali |

QRIS dan transfer dicatat manual. Aplikasi tidak terhubung ke bank mana pun, jadi pastikan uangnya sudah masuk sebelum menyelesaikan transaksi. Supaya kode QRIS tampil di layar pembayaran, taruh `qris.png` di `Dokumen\Kasir Stok\Preparation` sebelum pengaturan awal, atau pilih gambarnya nanti di Pengaturan.

Printer struknya harus sudah terpasang di Windows. Setelah itu pilih di **Pengaturan, Struk dan printer**, lalu cetak contohnya.

![Riwayat transaksi dengan pratinjau struk 58 mm](docs/gambar/id/riwayat.png)

![Daftar barang dengan formulir satu barang](docs/gambar/id/barang.png)

### Kasbon

Waktu membayar, pilih **Kasbon** lalu pilih pelanggannya. Sebagian boleh dibayar dulu. Cicilannya dicatat lewat menu **Kasbon**, dan melunasi belanja yang paling lama dulu. Kasbon lama dari buku catatan bisa dimasukkan Pemilik lewat **Koreksi kasbon**.

![Daftar pelanggan dan riwayat kasbonnya](docs/gambar/id/kasbon.png)

### Retur

Buka transaksinya di **Riwayat**, pilih **Retur barang**, lalu isi banyaknya. Isi dus bisa dikembalikan per biji. Untuk kasbon, sisa kasbonnya dipotong dulu dan yang kembali tunai hanya uang yang pernah dibayar. Jumlah yang harus diserahkan tetap tertulis di Riwayat. Barang rusak langsung dicatat keluar, jadi tidak ikut terjual lagi.

### Tutup kasir

Waktu mulai jualan, aplikasi menanyakan modal awal. Boleh dilewati, dan bisa dimatikan di Pengaturan. Uang yang diambil dari laci dicatat di **Tutup kasir**, misalnya untuk beli es batu. Waktu tutup, hitung uangnya dan isi hasilnya, lalu aplikasi menunjukkan selisihnya. Slipnya bisa dicetak.

![Tutup kasir dengan selisih seribu rupiah](docs/gambar/id/tutup-kasir.png)

### Laporan

Pilih tanggalnya, dan lihat omzet, laba kotor, cara bayar, serta barang terlaris. Retur mengurangi omzet di hari barangnya kembali. Tombol **Ekspor** menyimpannya sebagai PDF, Excel, CSV, ODS, atau HTML. CSV memakai pemisah yang diatur di Windows, supaya langsung rapi di Excel.

![Laporan satu minggu](docs/gambar/id/laporan.png)

### Google Sheets

Buka **Pengaturan, Google Sheets**, lalu pilih **Masuk dengan Google**. Browser terbuka, dan kamu memilih akunnya di sana. Cukup sekali.

Setelah itu ada dua cara mengirim laporan ke Google Drive-mu:

- Di layar **Laporan**, pilih tanggalnya, lalu **Ekspor** dan **Google Sheets**. Setiap kiriman menjadi file baru.
- Nyalakan **Kirim laporan setiap Tutup kasir**. Ada satu file untuk tiap bulan, dan isinya ditulis ulang setiap kali dikirim. Catatanmu sendiri aman di lembar lain atau di kolom sebelah kanan.

![Pengaturan Google Sheets dengan kirim otomatis menyala](docs/gambar/id/google-sheets.png)

Setelah login, akun Google-mu tetap terbuka di browser komputer itu. Kalau komputernya dipakai kasir juga, keluar dari Google di browsernya, supaya email dan laporanmu tidak bisa dibuka orang lain. Kasir Stok tetap bisa mengirim laporan.

Kasir Stok hanya bisa membuka file yang dibuatnya sendiri, dan laporannya tidak lewat pembuat aplikasi. Apa saja yang dikirim tertulis di [halaman privasi](docs/privasi.md).

### Impor barang

Di menu **Barang**, pilih **Impor**, lalu **Buka folder contoh**. Isi `contoh-barang.xlsx` dengan barangmu dan simpan dengan nama lain. Sebelum disimpan, aplikasi menunjukkan harga, modal, dan stok yang terbaca, juga barang yang bermasalah beserta alasannya. Penjelasan kolomnya ada di [CARA-IMPOR.txt](Preparation/CARA-IMPOR.txt).

Harga banyak barang bisa diganti sekaligus: ekspor daftar barangnya ke Excel, ganti harganya, lalu impor lagi dan pilih **Perbarui harga jualnya**.

Kalau barcode di Excel berubah jadi `8,99E+12`, barcodenya sudah rusak. Ubah kolomnya jadi Teks, lalu ketik lagi.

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
- Kasbon, uang laci, dan hasil Tutup kasir hanya bisa ditambah. Databasenya sendiri yang menolak kalau ada yang mengubahnya.
- PIN disimpan sebagai hash dengan salt. PIN yang salah berkali-kali mengunci akun untuk sementara.
- Internet hanya dipakai untuk Google Sheets, dan hanya setelah Pemilik masuk dengan Google. Login-nya dikunci oleh Windows dan tidak ikut dicadangkan.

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

Menu Google Sheets baru muncul kalau ada `google-client.json` di folder proyek. File itu didapat dengan [mendaftarkan aplikasinya ke Google](docs/daftar-google.md), gratis. Tanpa file itu, bagian lainnya tetap jalan.

Supaya bisa menjalankan aplikasinya tanpa menyentuh data toko, arahkan dulu ke folder lain:

```powershell
$env:KASIRSTOK_DATA_DIR = "$env:TEMP\kasir-stok-demo"
```

Aturan uang, stok, pengguna, dan cadangan ada di `src/core` dan tidak mengenal layar. Layarnya ada di `src/app`, dan semua yang memakai internet ada di `src/app/google`. Tiap bagian punya tes sendiri di `tests`.

## Keterbatasan

- Dibuat untuk satu komputer. Tidak ada sinkronisasi antarperangkat. Google Sheets hanya menerima laporan, jadi mengubah angka di sana tidak mengubah data toko.
- Data toko tersimpan per akun Windows. Kalau komputernya dipakai dengan dua akun, akun yang lain mulai dari toko kosong. Pakai akun yang sama setiap hari.
- Belum dicoba dengan printer thermal, scanner barcode, dan flashdisk sungguhan, juga belum di Windows 10. File Excel dan ODS-nya belum dibuka di Excel atau LibreOffice sungguhan. Kalau ada yang tidak cocok dengan alatmu, tolong [buat issue](https://github.com/NathanLABs/Kasir-Stok/issues) dan sebutkan modelnya. Langkah mencobanya ada di [docs/uji-manual-1.0.md](docs/uji-manual-1.0.md).
- File Excel lama (`.xls`) tidak bisa diimpor. Simpan ulang sebagai `.xlsx`.
- Koreksi kasbon hanya mengubah catatan utangnya. Uang yang benar-benar diterima dicatat lewat **Terima cicilan**, supaya hitungan lacinya cocok.
- Sebagian printer thermal tidak pernah melapor kalau kertasnya habis, jadi aplikasi tidak selalu tahu bahwa struknya tidak keluar.
- Kalau PIN Pemilik dan kode pemulihan sama-sama hilang, datanya tidak bisa dibuka lagi dari aplikasi.
- Databasenya tidak dienkripsi. Siapa pun yang bisa memakai akun Windows-mu bisa menyalin filenya.

## Lisensi

[MIT](LICENSE), hak cipta (c) 2026 Nathan William Tjang. Aplikasi ini memakai [Qt](https://www.qt.io) dengan lisensi LGPL dan huruf [Plus Jakarta Sans](https://github.com/tokotype/PlusJakartaSans) dengan lisensi [OFL](resources/fonts/OFL.txt). File Excel dan ODS dibungkus dengan [miniz](https://github.com/richgel999/miniz) (MIT).
