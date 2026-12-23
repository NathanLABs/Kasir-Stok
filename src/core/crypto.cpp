#include "core/crypto.h"

#include <windows.h>

#include <bcrypt.h>

namespace ks {

namespace {

PUCHAR bytes(const QByteArray &data)
{
    return reinterpret_cast<PUCHAR>(const_cast<char *>(data.constData()));
}

} // namespace

QByteArray pbkdf2Sha256(const QByteArray &secret, const QByteArray &salt, int rounds)
{
    QByteArray key(32, '\0');
    const auto status = BCryptDeriveKeyPBKDF2(BCRYPT_HMAC_SHA256_ALG_HANDLE, bytes(secret), ULONG(secret.size()),
                                              bytes(salt), ULONG(salt.size()), ULONGLONG(rounds),
                                              reinterpret_cast<PUCHAR>(key.data()), ULONG(key.size()), 0);
    if (!BCRYPT_SUCCESS(status))
        qFatal("BCryptDeriveKeyPBKDF2 gagal: 0x%08lx", static_cast<unsigned long>(status));
    return key;
}

QByteArray randomBytes(int count)
{
    QByteArray data(count, '\0');
    const auto status = BCryptGenRandom(nullptr, reinterpret_cast<PUCHAR>(data.data()), ULONG(count),
                                        BCRYPT_USE_SYSTEM_PREFERRED_RNG);
    if (!BCRYPT_SUCCESS(status))
        qFatal("BCryptGenRandom gagal: 0x%08lx", static_cast<unsigned long>(status));
    return data;
}

bool sameSecret(const QByteArray &a, const QByteArray &b)
{
    if (a.size() != b.size())
        return false;
    unsigned char difference = 0;
    for (qsizetype i = 0; i < a.size(); ++i)
        difference |= static_cast<unsigned char>(a[i] ^ b[i]);
    return difference == 0;
}

} // namespace ks
