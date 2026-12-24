#include "app/sound.h"

#include <QtEndian>

#include <cmath>
#include <numbers>

#include <windows.h>

#include <mmsystem.h>

namespace ks {

namespace {

constexpr int kRate = 22050;
constexpr int kFade = kRate * 6 / 1000; // naik dan turun perlahan supaya tidak meletup
constexpr double kVolume = 0.45;

struct Tone
{
    double hertz; // 0: diam
    int ms;
};

QByteArray samples(std::initializer_list<Tone> tones)
{
    QByteArray data;
    for (const auto &tone : tones) {
        const int count = kRate * tone.ms / 1000;
        for (int i = 0; i < count; ++i) {
            const double edge = std::min(1.0, double(std::min(i, count - 1 - i)) / kFade);
            const double wave = std::sin(2 * std::numbers::pi * tone.hertz * i / kRate);
            const auto sample = qToLittleEndian(qint16(wave * edge * kVolume * 32767));
            data.append(reinterpret_cast<const char *>(&sample), sizeof sample);
        }
    }
    return data;
}

template <class T>
void put(QByteArray &data, T value)
{
    value = qToLittleEndian(value);
    data.append(reinterpret_cast<const char *>(&value), sizeof value);
}

void playOnSpeaker(Beep beep)
{
    // Dimainkan di belakang layar, jadi datanya harus tetap ada setelah fungsi ini selesai.
    static const QByteArray ok = beepWave(Beep::Ok);
    static const QByteArray fail = beepWave(Beep::Fail);
    const auto &wave = beep == Beep::Ok ? ok : fail;
    PlaySoundW(reinterpret_cast<LPCWSTR>(wave.constData()), nullptr, SND_MEMORY | SND_ASYNC | SND_NODEFAULT);
}

std::function<void(Beep)> &player()
{
    static std::function<void(Beep)> current = playOnSpeaker;
    return current;
}

} // namespace

QByteArray beepWave(Beep beep)
{
    const auto data = beep == Beep::Ok ? samples({{1568, 70}}) : samples({{392, 120}, {0, 30}, {294, 150}});
    QByteArray wave = "RIFF";
    put(wave, quint32(36 + data.size()));
    wave += "WAVEfmt ";
    put(wave, quint32(16));
    put(wave, quint16(1)); // PCM
    put(wave, quint16(1)); // satu saluran
    put(wave, quint32(kRate));
    put(wave, quint32(kRate * 2));
    put(wave, quint16(2));
    put(wave, quint16(16));
    wave += "data";
    put(wave, quint32(data.size()));
    return wave + data;
}

void playBeep(Beep beep)
{
    if (player())
        player()(beep);
}

void setBeepPlayer(std::function<void(Beep)> replacement)
{
    player() = std::move(replacement);
}

} // namespace ks
