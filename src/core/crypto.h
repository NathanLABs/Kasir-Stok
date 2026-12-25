#pragma once

#include <QByteArray>

namespace ks {

// pakai CNG bawaan Windows
QByteArray pbkdf2Sha256(const QByteArray &secret, const QByteArray &salt, int rounds);
QByteArray randomBytes(int count);
bool sameSecret(const QByteArray &a, const QByteArray &b);

} // namespace ks
