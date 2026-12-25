#pragma once

#include <QByteArray>

#include <functional>

namespace ks {

enum class Beep { Ok, Fail };

QByteArray beepWave(Beep beep);
void playBeep(Beep beep);

void setBeepPlayer(std::function<void(Beep)> player);

} // namespace ks
