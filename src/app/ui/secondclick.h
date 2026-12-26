#pragma once

namespace ks {

// banyak orang klik dua kali, klik keduanya tidak boleh mengenai tombol lain
void watchClicks();

void ignoreSecondClick(bool briefly = false);

} // namespace ks
