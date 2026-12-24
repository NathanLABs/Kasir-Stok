#pragma once

namespace ks {

void watchClicks(); // sekali, waktu aplikasi dimulai

// Banyak orang mengklik dua kali. Kalau klik pertama menutup dialog atau mengganti isi layar, klik keduanya jatuh ke
// apa pun yang baru muncul di tempat itu. Panggil setelah tampilannya berganti: klik berikutnya di tempat yang sama
// diabaikan selama jeda klik dua kali. Tidak ada akibatnya kalau yang mengganti layar adalah keyboard.
void ignoreSecondClick();

} // namespace ks
