#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"

#include <QList>

namespace ks {

enum class Role { Cashier = 0, Owner = 1 };

struct User
{
    qint64 id = 0;
    QString name;
    Role role = Role::Cashier;
    bool active = true;
};

// "30 detik" atau "15 menit", menurut bahasa aplikasi.
QString waitText(int seconds);

bool isValidPin(const QString &pin); // 4 sampai 6 angka

// Pengguna, PIN, dan kode pemulihan. Lima kali salah mengunci 30 detik, lalu berlipat sampai 15 menit.
// Hitungannya disimpan di database, jadi tidak hilang saat aplikasi ditutup.
class AuthService
{
public:
    AuthService(Database &db, const Clock &clock, int rounds = 600'000);

    bool hasOwner() const;
    static QString newRecoveryCode(); // "XXXX-XXXX-XXXX"
    // Mengembalikan kode pemulihan. Kodenya boleh disiapkan lebih dulu, supaya bisa dicatat sebelum disimpan.
    Result<QString> createOwner(const QString &name, const QString &pin, const QString &code = newRecoveryCode());
    Result<qint64> addCashier(const QString &name, const QString &pin, const Actor &actor);
    Result<void> setActive(qint64 id, bool active, const Actor &actor);
    Result<void> changePin(qint64 id, const QString &pin, const Actor &actor);
    QList<User> users(bool includeInactive = false) const; // kasir urut nama, Pemilik terakhir

    Result<User> login(qint64 id, const QString &pin);
    Result<User> verifyOwner(const QString &pin); // memakai hitungan salah yang sama dengan login Pemilik
    int lockedSeconds(qint64 id);                 // 0 kalau tidak terkunci

    Result<QString> resetOwnerPin(const QString &code, const QString &newPin); // mengembalikan kode baru
    Result<QString> renewRecoveryCode(const Actor &actor);

    // Benar kalau pelakunya Pemilik, atau Pemilik mengizinkannya.
    bool allowed(const Actor &actor) const;

private:
    struct Secret
    {
        QByteArray hash;
        QByteArray salt;
        int rounds = 0;
        int failed = 0;
        qint64 lockedUntil = 0;
    };

    std::optional<User> user(qint64 id) const;
    std::optional<qint64> ownerId() const;
    Secret makeSecret(const QByteArray &plain) const;
    Secret loadUserSecret(qint64 id) const;
    bool saveUserCounters(qint64 id, const Secret &secret);
    Result<void> storePin(qint64 id, const QString &pin);
    Result<QString> storeRecoveryCode(const QString &code);
    int remaining(const Secret &secret) const;
    bool capLock(Secret &secret) const; // benar kalau kuncinya baru saja diperpendek dan perlu disimpan
    template <class Save>
    Result<void> check(Secret secret, const QByteArray &input, bool isPin, Save save);

    Database &m_db;
    const Clock &m_clock;
    int m_rounds;
};

} // namespace ks
