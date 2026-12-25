#pragma once

namespace ks {

// Banyak orang mengklik dua kali. Kalau klik pertama membuka dialog, mengganti halaman, atau menghapus baris, klik
// keduanya jatuh ke apa pun yang baru muncul di tempat itu. Karena itu klik susulan di titik yang sama hanya berlaku
// kalau yang ada di bawah kursor masih benda yang sama.
void watchClicks(); // sekali, waktu aplikasi dimulai

// Untuk benda yang sama tetapi artinya sudah berganti, misalnya tombol Lanjut di langkah berikutnya: klik susulannya
// diabaikan. Tidak ada akibatnya kalau yang menggantinya keyboard. Biasanya berlaku selama masih diklik cepat; dengan
// briefly hanya selama satu jeda klik dua kali, supaya yang terus mengklik tetap dilayani.
void ignoreSecondClick(bool briefly = false);

} // namespace ks
