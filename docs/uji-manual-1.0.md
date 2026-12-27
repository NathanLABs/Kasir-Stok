# Uji manual versi 1.0

Tes otomatis sudah mencoba hitungan, stok, kasbon, retur, laci uang, laporan, cadangan, kiriman ke Google tiruan, dan semua layar. Daftar ini untuk hal yang hanya bisa dicoba dengan alat dan akun sungguhan. Isi kolom hasilnya dengan "ya", "tidak", atau catatan singkat.

Pakai data percobaan dulu, supaya toko aslimu tidak berisi transaksi contoh. Buka PowerShell, lalu jalankan dua baris ini:

```powershell
$env:KASIRSTOK_DATA_DIR = "$env:TEMP\kasir-stok-uji"
```

```powershell
& "$env:LOCALAPPDATA\Programs\Kasir Stok\KasirStok.exe"
```

Kalau sudah selesai, hapus folder `%TEMP%\kasir-stok-uji` dan buka Kasir Stok seperti biasa.

## Printer 58 mm

Merek dan model: ....................

| Langkah | Yang harus terjadi | Hasil |
|---|---|---|
| Pengaturan, Struk dan printer: pilih printernya, 58 mm, lalu Cetak contoh | Struk keluar, tidak terpotong di kiri atau kanan, dan tulisannya terbaca | |
| Isi logo toko lalu cetak contoh lagi | Logo tercetak hitam dan jelas | |
| Jual 2 barang tunai | Struk keluar sendiri. Total dan kembaliannya sama dengan di layar | |
| Jual 15 barang berbeda | Struk panjang keluar utuh, tidak terbagi dua | |
| Riwayat: Cetak ulang | Ada tulisan Salinan | |
| Cabut kabel printer, lalu jual 1 barang | Transaksi tersimpan, dan layar bilang struk belum tercetak | |
| Pasang lagi kabelnya, tekan Cetak ulang struk | Struk keluar sekali saja, tanpa tulisan Salinan | |
| Keluarkan kertasnya, lalu jual 1 barang | Transaksi tersimpan. Catat apakah layar tahu kertasnya habis | |
| Riwayat: retur 1 barang dari transaksi tadi, lalu Cetak ulang | Di bawah pembayarannya ada barang yang kembali dan total setelah retur | |
| Tutup kasir: isi hasil hitungan yang kurang seribu, lalu tutup | Slip keluar sendiri, dan selisihnya sama dengan di layar | |
| Tutup kasir, Sebelumnya: Cetak slip | Slip yang sama keluar lagi | |

## Printer 80 mm

Merek dan model: ....................

| Langkah | Yang harus terjadi | Hasil |
|---|---|---|
| Pilih 80 mm lalu Cetak contoh | Nama, banyaknya, dan harga ada di satu baris | |
| Jual 2 barang tunai | Struk keluar utuh | |
| Tutup kasir, lalu cetak slipnya | Slip keluar utuh, tidak terpotong di kanan | |

## Scanner

Merek dan model: ....................

| Langkah | Yang harus terjadi | Hasil |
|---|---|---|
| Layar Barang: scan barang yang belum terdaftar | Formulir baru terbuka dengan barcode yang benar | |
| Layar Kasir: klik tempat kosong, lalu scan | Barang masuk keranjang dan ada bunyi pendek | |
| Scan barang yang sama tiga kali dengan cepat | Banyaknya menjadi 3 | |
| Tekan F12, lalu scan satu barang | Uang diterima tetap kosong, transaksi belum selesai, dan ada bunyi gagal | |
| Pilih QRIS, lalu scan satu barang | Transaksi belum selesai | |
| Selesaikan pembayaran. Selagi kembaliannya tampil, scan barang pembeli berikutnya | Barangnya masuk ke transaksi baru, dan kolom cari tetap kosong | |
| Layar Barang: isi nama dan harga barang baru, scan barcodenya, lalu langsung scan barang lain | Ditanya mau disimpan dulu atau tidak. Barcode yang pertama tidak berubah | |
| Layar Riwayat: scan satu barang | Hanya muncul pesan, tidak ada yang berubah | |
| Scan dengan Caps Lock menyala | Barcode angka tetap dikenali | |

Kalau barcode muncul sebagai ketikan di kolom cari, scannernya mengirim huruf terlalu lambat. Cari setelan "inter-character delay" di buku petunjuknya dan ubah ke 0.

## Flashdisk

| Langkah | Yang harus terjadi | Hasil |
|---|---|---|
| Pengaturan, Cadangan: pilih folder di flashdisk | Muncul pesan cadangan selesai, dan filenya ada di flashdisk | |
| Cabut flashdisk, lalu Cadangkan sekarang | Muncul pesan flashdisk tidak terpasang. Cadangan di komputer tetap dibuat | |
| Pasang di lubang USB lain, lalu Cadangkan sekarang | Tersalin lagi, walau huruf drivenya berubah | |
| Jual 1 barang, lalu matikan Windows tanpa menutup Kasir Stok. Nyalakan lagi dan lihat file hari itu di flashdisk sebelum membuka aplikasinya | Jam filenya sama dengan waktu komputernya dimatikan | |
| Di komputer lain: pasang Kasir Stok, pilih Pulihkan dari cadangan, ambil file dari flashdisk | Barang, stok, dan riwayatnya sama. PIN lama berlaku | |

## Laci uang, satu hari jualan

Pakai uang sungguhan, supaya kelihatan apakah hitungannya cocok.

| Langkah | Yang harus terjadi | Hasil |
|---|---|---|
| Pagi: hitung uang di laci, lalu isi modal awalnya | Tidak ditanya lagi sampai besok | |
| Jualan seperti biasa. Ambil uang dari laci dan catat di Tutup kasir | Catatannya muncul di daftar | |
| Terima satu cicilan kasbon, dan satu retur | Dua-duanya tercatat | |
| Malam: hitung uangnya, isi hasilnya, lalu Lihat selisih | Selisihnya nol, atau sebesar kembalian yang memang salah | |
| Biarkan tidak ditutup sampai besok | Paginya muncul pengingat, dan jualan tetap bisa | |

## File Excel, CSV, dan ODS

| Langkah | Yang harus terjadi | Hasil |
|---|---|---|
| Laporan: ekspor ke Excel, lalu buka di Excel | Terbuka tanpa pesan perbaikan. Ada lima lembar, tanggal dan uangnya rapi | |
| Ekspor yang sama ke CSV, lalu klik dua kali filenya | Tiap kolom di tempatnya sendiri, tidak menumpuk di kolom A | |
| Ekspor ke ODS, lalu buka di LibreOffice atau Google Sheets | Isinya sama dengan yang di Excel | |
| Biarkan file Excelnya terbuka, lalu ekspor lagi ke nama yang sama | Muncul pesan filenya sedang dibuka program lain. Isi lamanya tetap | |
| Barang, Impor: isi file contoh di Excel, simpan, lalu impor | Semua barangnya siap | |
| Ketik satu barcode di Excel tanpa mengubah kolomnya jadi Teks, lalu impor | Barcodenya benar, atau barangnya ditandai bermasalah. Tidak boleh tersimpan dengan barcode yang salah | |

## Google Sheets

Perlu internet dan akun Google. Laporan contohnya akan masuk ke Google Drive akun itu.

| Langkah | Yang harus terjadi | Hasil |
|---|---|---|
| Pengaturan, Google Sheets: Halaman privasi | Halaman privasinya terbuka di browser, sesuai bahasa aplikasi | |
| Pengaturan, Google Sheets: Masuk dengan Google | Browser terbuka. Setelah diizinkan, halamannya meminta kembali ke Kasir Stok | |
| Di halaman itu, klik keluar dari Google di browser ini, lalu kirim satu laporan | Browsernya keluar dari Google, dan laporannya tetap terkirim | |
| Lihat Pengaturan lagi | Alamat email akunnya tampil | |
| Laporan: Ekspor, Google Sheets, lalu Buka filenya | Ada lima lembar. Omzetnya sama dengan di layar Laporan, uangnya tertulis seperti 1.500.000, dan tanggalnya seperti 23/12/2026 | |
| Buka file yang sama di HP | Terbuka di aplikasi Google Sheets | |
| Nyalakan Kirim laporan setiap Tutup kasir, jual 1 barang, lalu Tutup kasir | Beberapa detik kemudian ada file bulan ini | |
| Tulis catatan di lembar baru di file itu, lalu Tutup kasir lagi | Angkanya diperbarui, dan catatannya masih ada | |
| Matikan internet, jual 1 barang, lalu Tutup kasir | Kasir tetap bisa ditutup tanpa menunggu. Di Pengaturan tertulis Menunggu dikirim | |
| Nyalakan lagi internetnya, tunggu sampai lima menit | Laporannya terkirim sendiri | |
| Hapus file bulan itu di Google Drive, lalu Kirim sekarang | Dibuatkan file baru | |
| Keluar dari Google, lalu lihat myaccount.google.com/connections | Kasir Stok sudah tidak ada di daftar | |
| Masuk lagi dengan akun yang sama, nyalakan kirim otomatis, lalu Kirim sekarang | Catat apakah yang diperbarui file bulan yang sama, atau dibuatkan file baru | |

## Memperbarui dari versi sebelumnya

| Langkah | Yang harus terjadi | Hasil |
|---|---|---|
| Salin folder `%LOCALAPPDATA%\KasirStok` ke tempat aman | | |
| Pasang 1.0 di atas versi lama, lalu buka | Barang, stok, dan riwayatnya sama | |
| Kalau versi lamanya 0.1, lihat folder `cadangan` di sana | Ada file `sebelum-pembaruan_v1_` dengan tanggal hari itu | |

## Komputer lain

| Langkah | Yang harus terjadi | Hasil |
|---|---|---|
| Pasang di Windows 10 | Terpasang tanpa meminta hak administrator, dan aplikasinya terbuka | |
| Pasang di laptop layar kecil (1366×768, atau Full HD dengan skala 150%) | Tombol Bayar terlihat utuh | |
| Baca semua halaman pemasangan | Tulisannya berbahasa Indonesia dan tidak terpotong | |
| Hapus lewat Pengaturan Windows | Muncul pesan bahwa data toko tetap disimpan | |

## Mati lampu

Coba hanya dengan data percobaan.

| Langkah | Yang harus terjadi | Hasil |
|---|---|---|
| Isi keranjang, lalu cabut listriknya | Setelah menyala, keranjangnya masih ada | |
| Tekan Terima uang, lalu langsung cabut listriknya | Transaksinya tersimpan utuh atau tidak ada sama sekali. Stoknya cocok | |
