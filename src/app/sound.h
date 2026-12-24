#pragma once

#include <QByteArray>

#include <functional>

namespace ks {

enum class Beep { Ok, Fail }; // satu nada tinggi pendek, atau dua nada turun

QByteArray beepWave(Beep beep); // berkas WAV di memori
void playBeep(Beep beep);       // tidak menunggu bunyinya selesai

// Mengganti pemutarnya. Tes memakainya supaya komputer tidak ikut berbunyi.
void setBeepPlayer(std::function<void(Beep)> player);

} // namespace ks
