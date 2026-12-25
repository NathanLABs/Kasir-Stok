# Uji manual versi 0.1

Tes otomatis sudah mencoba hitungan, stok, pembatalan, cadangan, dan semua layar. Daftar ini untuk hal yang hanya bisa dicoba dengan alat sungguhan. Isi kolom hasilnya dengan "ya", "tidak", atau catatan singkat.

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

## Printer 80 mm

Merek dan model: ....................

| Langkah | Yang harus terjadi | Hasil |
|---|---|---|
| Pilih 80 mm lalu Cetak contoh | Nama, banyaknya, dan harga ada di satu baris | |
| Jual 2 barang tunai | Struk keluar utuh | |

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
