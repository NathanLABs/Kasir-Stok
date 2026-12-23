#pragma once

#include <QByteArray>

namespace ks {

// Fungsi kripto bawaan Windows (CNG).
QByteArray pbkdf2Sha256(const QByteArray &secret, const QByteArray &salt, int rounds); // 32 byte
QByteArray randomBytes(int count);
bool sameSecret(const QByteArray &a, const QByteArray &b); // lama membandingkannya tidak bergantung isinya

} // namespace ks
