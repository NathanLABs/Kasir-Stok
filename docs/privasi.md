# Privasi

[English](privacy.md)

Kasir Stok tidak mengirim apa pun ke pembuatnya. Tidak ada iklan, pelacakan, atau laporan pemakaian. Data toko disimpan di komputer toko.

## Google Sheets

Internet hanya dipakai untuk Google Sheets, dan hanya setelah Pemilik masuk dengan Google.

**Yang dikirim:** laporan yang dipilih Pemilik. Isinya nama toko, omzet, laba kotor, uang retur, cara bayar, barang terjual, dan daftar transaksi. Nama kasir dan nama pelanggan kasbon ikut tertulis di daftar transaksi. PIN, nomor telepon, sisa kasbon, stok, dan cadangan tidak dikirim.

**Kapan dikirim:** waktu Pemilik memilih Google Sheets di tombol Ekspor. Kalau **Kirim laporan setiap Tutup kasir** dinyalakan, laporan bulan itu juga dikirim setiap kasir ditutup.

**Ke mana:** langsung dari komputer toko ke Google Drive akun yang dipilih Pemilik. Pembuat aplikasi tidak menerima salinannya.

**Izin yang diminta:** hanya file yang dibuat Kasir Stok sendiri (`drive.file`). File lain di Google Drive tidak bisa dibaca. Alamat email akunnya dibaca untuk ditampilkan di Pengaturan.

**Login Google:** disimpan di komputer itu, dikunci oleh Windows untuk akun Windows yang dipakai, dan tidak ikut dicadangkan. Kata sandi Google diketik di browser dan tidak pernah terlihat oleh aplikasi. Akunmu tetap terbuka di browser itu, jadi keluar dari Google di sana kalau komputernya dipakai orang lain juga.

Pemakaian informasi dari Google API oleh Kasir Stok mengikuti [Google API Services User Data Policy](https://developers.google.com/terms/api-services-user-data-policy), termasuk ketentuan Limited Use.

## Berhenti

Buka **Pengaturan, Google Sheets**, lalu pilih **Keluar dari Google**. Login-nya dihapus dari komputer dan izinnya dicabut. Kalau waktu itu internetnya putus, izinnya belum tercabut. Cabut sendiri di [myaccount.google.com/connections](https://myaccount.google.com/connections).

Laporan yang sudah terkirim tetap ada di Google Drive. Hapus sendiri di sana kalau tidak diperlukan.

## Pertanyaan

Kirim lewat [Issues di GitHub](https://github.com/NathanLABs/Kasir-Stok/issues). Jangan tulis data toko di sana, karena semua orang bisa membacanya.
