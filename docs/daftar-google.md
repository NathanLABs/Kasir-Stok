# Mendaftarkan Kasir Stok ke Google

[English](google-setup.md)

Kirim ke Google Sheets perlu satu pendaftaran di Google Cloud. Pembuat aplikasi mendaftar sekali, lalu toko lain tinggal masuk dengan akun Google mereka. Gratis, tidak perlu kartu kredit, dan selesai dalam 10 sampai 15 menit.

Kalau kamu memakai installer dari halaman rilis, lewati halaman ini. Ini hanya untuk yang membangun aplikasinya sendiri.

Sebelum mulai: alamat email yang dipakai di sini bisa terlihat oleh orang yang masuk dengan Google. Kalau tidak mau email pribadimu terlihat, pakai akun Google lain khusus untuk aplikasi ini.

## 1. Buat proyek

1. Buka [console.cloud.google.com/projectcreate](https://console.cloud.google.com/projectcreate) dan masuk dengan akun Google.
2. Kalau baru pertama kali, pilih negara dan setujui ketentuannya.
3. Isi **Project name** dengan `Kasir Stok`, lalu pilih **Create**.
4. Tunggu sampai proyeknya jadi, lalu pastikan `Kasir Stok` yang terpilih di bagian atas halaman.

## 2. Nyalakan dua layanan

Buka dua halaman ini dan pilih **Enable** di masing-masing:

- [Google Sheets API](https://console.cloud.google.com/apis/library/sheets.googleapis.com)
- [Google Drive API](https://console.cloud.google.com/apis/library/drive.googleapis.com)

## 3. Isi keterangan aplikasi

1. Buka [console.cloud.google.com/auth/overview](https://console.cloud.google.com/auth/overview), lalu pilih **Get started**.
2. **App name**: `Kasir Stok`. **User support email**: pilih emailmu. Lanjut dengan **Next**.
3. **Audience**: pilih **External**, lalu **Next**.
4. **Contact information**: isi emailmu, lalu **Next**.
5. Baca dan centang persetujuannya, pilih **Continue**, lalu **Create**.
6. Buka [console.cloud.google.com/auth/branding](https://console.cloud.google.com/auth/branding), isi tautannya, lalu pilih **Save**. Google mewajibkan halaman privasi untuk aplikasi yang dibuka untuk umum.
   - **Application home page**: `https://github.com/NathanLABs/Kasir-Stok`
   - **Application privacy policy link**: `https://github.com/NathanLABs/Kasir-Stok/blob/main/docs/privasi.md`
   - **Authorized domains**: pilih **Add domain**, lalu isi `github.com`

Logonya dikosongkan saja. Kalau diisi, aplikasinya harus diverifikasi Google dulu.

## 4. Pilih izinnya

1. Buka [console.cloud.google.com/auth/scopes](https://console.cloud.google.com/auth/scopes), lalu pilih **Add or remove scopes**.
2. Di kotak **Manually add scopes** paling bawah, tempel baris ini:

   ```
   https://www.googleapis.com/auth/drive.file
   ```

3. Pilih **Add to table**, lalu **Update**, lalu **Save**.

Izin ini hanya membuka file yang dibuat Kasir Stok sendiri. File lain di Google Drive tidak bisa dibaca.

## 5. Terbitkan

1. Buka [console.cloud.google.com/auth/audience](https://console.cloud.google.com/auth/audience).
2. Pilih **Publish app**, lalu **Confirm**. Statusnya berubah menjadi **In production**.

Jangan dilewati. Selama statusnya masih **Testing**, login setiap toko habis setelah tujuh hari.

Aplikasinya tidak perlu diverifikasi Google, karena izinnya termasuk yang tidak sensitif. Tanpa verifikasi, halaman izin Google bisa saja tidak menampilkan nama Kasir Stok. Verifikasi nama perlu domain milik sendiri.

## 6. Ambil kuncinya

1. Buka [console.cloud.google.com/auth/clients](https://console.cloud.google.com/auth/clients), lalu pilih **Create client**.
2. **Application type**: **Desktop app**. **Name**: `Kasir Stok Windows`. Yang lain dibiarkan kosong. Pilih **Create**.
3. Di jendela yang muncul, pilih **Download JSON**. Google hanya menampilkannya sekali.
4. Ganti nama filenya menjadi `google-client.json`, lalu pindahkan ke folder proyek ini, sejajar dengan `README.md`.

Jangan unggah atau bagikan file itu. Git sudah mengabaikannya. Setelah itu buat installernya seperti biasa, dan menu Google Sheets muncul di Pengaturan.
