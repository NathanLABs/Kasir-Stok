#include "core/auth.h"

#include "core/audit.h"
#include "core/crypto.h"
#include "core/settings.h"

#include <QCoreApplication>

#include <algorithm>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kFreeAttempts = 5;
constexpr int kFirstLock = 30;
constexpr int kLongestLock = 900;
constexpr auto kCodeLetters = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789"_L1; // 32 huruf, tanpa I, O, 0, dan 1 yang mirip

QByteArray normalizedCode(const QString &code)
{
    QByteArray plain;
    for (const QChar c : code.toUpper()) {
        if (c.isLetterOrNumber())
            plain += c.toLatin1();
    }
    return plain;
}

} // namespace

QString waitText(int seconds)
{
    if (seconds < 60)
        return QCoreApplication::translate("Errors", "%1 detik").arg(seconds);
    return QCoreApplication::translate("Errors", "%1 menit").arg((seconds + 59) / 60);
}

bool isValidPin(const QString &pin)
{
    return pin.size() >= 4 && pin.size() <= 6
        && std::all_of(pin.begin(), pin.end(), [](QChar c) { return c >= u'0' && c <= u'9'; });
}

QString AuthService::newRecoveryCode()
{
    QString code;
    const auto random = randomBytes(12);
    for (int i = 0; i < random.size(); ++i) {
        if (i > 0 && i % 4 == 0)
            code += u'-';
        code += QChar(kCodeLetters[static_cast<unsigned char>(random[i]) % 32]);
    }
    return code;
}

AuthService::AuthService(Database &db, const Clock &clock, int rounds) : m_db(db), m_clock(clock), m_rounds(rounds) {}

std::optional<User> AuthService::user(qint64 id) const
{
    Query q(m_db, u"SELECT id, name, role, active FROM users WHERE id = ?"_s, {id});
    if (!q.next())
        return {};
    return User{q.i64(0), q.text(1), Role(q.i32(2)), q.flag(3)};
}

std::optional<qint64> AuthService::ownerId() const
{
    Query q(m_db, u"SELECT id FROM users WHERE role = 1"_s);
    if (!q.next())
        return {};
    return q.i64(0);
}

bool AuthService::hasOwner() const
{
    return ownerId().has_value();
}

bool AuthService::allowed(const Actor &actor) const
{
    const auto owner = ownerId();
    return owner && (actor.userId == *owner || actor.approvedBy == owner);
}

QList<User> AuthService::users(bool includeInactive) const
{
    QList<User> list;
    Query q(m_db, u"SELECT id, name, role, active FROM users WHERE active = 1 OR ? ORDER BY role, name"_s,
            {includeInactive});
    while (q.next())
        list << User{q.i64(0), q.text(1), Role(q.i32(2)), q.flag(3)};
    return list;
}

AuthService::Secret AuthService::makeSecret(const QByteArray &plain) const
{
    Secret secret;
    secret.salt = randomBytes(16);
    secret.rounds = m_rounds;
    secret.hash = pbkdf2Sha256(plain, secret.salt, secret.rounds);
    return secret;
}

AuthService::Secret AuthService::loadUserSecret(qint64 id) const
{
    Query q(m_db, u"SELECT pin_hash, pin_salt, pin_rounds, failed_count, locked_until FROM users WHERE id = ?"_s, {id});
    if (!q.next())
        return {};
    return {q.blob(0), q.blob(1), q.i32(2), q.i32(3), q.i64(4)};
}

bool AuthService::saveUserCounters(qint64 id, const Secret &secret)
{
    return Query(m_db, u"UPDATE users SET failed_count = ?, locked_until = ? WHERE id = ?"_s,
                 {secret.failed, secret.lockedUntil, id})
        .ok();
}

int AuthService::remaining(const Secret &secret) const
{
    const qint64 left = secret.lockedUntil - toStored(m_clock.now());
    if (left <= 0)
        return 0;
    return int(std::min<qint64>((left + 999) / 1000, kLongestLock)); // jam yang mundur tidak memperpanjang kunci
}

// Jam yang mundur membuat kuncinya berakhir jauh di masa depan. Batas 15 menitnya disimpan, supaya hitungannya berjalan.
bool AuthService::capLock(Secret &secret) const
{
    const qint64 until = toStored(m_clock.now()) + qint64(remaining(secret)) * 1000;
    if (until >= secret.lockedUntil)
        return false;
    secret.lockedUntil = until;
    return true;
}

int AuthService::lockedSeconds(qint64 id)
{
    auto secret = loadUserSecret(id);
    const int wait = remaining(secret);
    if (wait > 0 && capLock(secret))
        saveUserCounters(id, secret);
    return wait;
}

template <class Save>
Result<void> AuthService::check(Secret secret, const QByteArray &input, bool isPin, Save save)
{
    if (const int wait = remaining(secret); wait > 0) {
        if (capLock(secret) && !save(secret))
            return ErrorCode::SaveFailed;
        return {ErrorCode::PinLocked, {waitText(wait)}};
    }
    if (!secret.hash.isEmpty() && sameSecret(pbkdf2Sha256(input, secret.salt, secret.rounds), secret.hash)) {
        if (secret.failed != 0 || secret.lockedUntil != 0) {
            secret.failed = 0;
            secret.lockedUntil = 0;
            if (!save(secret))
                return ErrorCode::SaveFailed;
        }
        return {};
    }

    ++secret.failed;
    int lock = 0;
    if (secret.failed >= kFreeAttempts) {
        lock = std::min(kFirstLock << std::min(secret.failed - kFreeAttempts, 10), kLongestLock);
        secret.lockedUntil = toStored(m_clock.now()) + qint64(lock) * 1000;
    }
    if (!save(secret)) // tanpa catatan, percobaan tidak terbatas
        return ErrorCode::SaveFailed;
    if (lock > 0)
        return {ErrorCode::PinLocked, {waitText(lock)}};
    if (!isPin)
        return ErrorCode::WrongRecoveryCode;
    return {ErrorCode::WrongPin, {QString::number(kFreeAttempts - secret.failed)}};
}

Result<User> AuthService::login(qint64 id, const QString &pin)
{
    const auto who = user(id);
    if (!who || !who->active)
        return ErrorCode::UserInactive;
    if (!isValidPin(pin))
        return ErrorCode::InvalidPin;
    const auto checked = check(loadUserSecret(id), pin.toLatin1(), true,
                               [&](const Secret &secret) { return saveUserCounters(id, secret); });
    if (!checked.ok())
        return checked.error();
    return *who;
}

Result<User> AuthService::verifyOwner(const QString &pin)
{
    const auto owner = ownerId();
    if (!owner)
        return ErrorCode::NeedsOwner;
    return login(*owner, pin);
}

Result<QString> AuthService::createOwner(const QString &name, const QString &pin, const QString &code)
{
    if (hasOwner())
        return ErrorCode::OwnerExists;
    const auto cleaned = name.simplified();
    if (cleaned.isEmpty())
        return ErrorCode::NameRequired;
    if (!isValidPin(pin))
        return ErrorCode::InvalidPin;
    const auto secret = makeSecret(pin.toLatin1());
    Transaction transaction(m_db);
    Query q(m_db, u"INSERT INTO users(name, role, pin_hash, pin_salt, pin_rounds) VALUES (?, 1, ?, ?, ?)"_s,
            {cleaned, secret.hash, secret.salt, secret.rounds});
    if (!q.ok())
        return {ErrorCode::SaveFailed, {}, q.error()};
    auto stored = storeRecoveryCode(code);
    if (!stored.ok())
        return stored;
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return stored;
}

Result<qint64> AuthService::addCashier(const QString &name, const QString &pin, const Actor &actor)
{
    if (!allowed(actor))
        return ErrorCode::NeedsOwner;
    const auto cleaned = name.simplified();
    if (cleaned.isEmpty())
        return ErrorCode::NameRequired;
    if (!isValidPin(pin))
        return ErrorCode::InvalidPin;
    Query taken(m_db, u"SELECT 1 FROM users WHERE name = ?"_s, {cleaned});
    if (taken.next())
        return {ErrorCode::NameTaken, {cleaned}};
    const auto secret = makeSecret(pin.toLatin1());
    Query q(m_db, u"INSERT INTO users(name, role, pin_hash, pin_salt, pin_rounds) VALUES (?, 0, ?, ?, ?)"_s,
            {cleaned, secret.hash, secret.salt, secret.rounds});
    if (!q.ok())
        return {ErrorCode::SaveFailed, {}, q.error()};
    return q.lastId();
}

Result<void> AuthService::setActive(qint64 id, bool active, const Actor &actor)
{
    if (!allowed(actor) || id == ownerId())
        return ErrorCode::NeedsOwner;
    Query q(m_db, u"UPDATE users SET active = ? WHERE id = ?"_s, {active, id});
    if (!q.ok() || q.changed() != 1)
        return {ErrorCode::SaveFailed, {}, q.error()};
    return {};
}

Result<void> AuthService::storePin(qint64 id, const QString &pin)
{
    const auto secret = makeSecret(pin.toLatin1());
    Query q(m_db, u"UPDATE users SET pin_hash = ?, pin_salt = ?, pin_rounds = ?, failed_count = 0, locked_until = 0"
                  " WHERE id = ?"_s,
            {secret.hash, secret.salt, secret.rounds, id});
    if (!q.ok() || q.changed() != 1)
        return {ErrorCode::SaveFailed, {}, q.error()};
    return {};
}

Result<void> AuthService::changePin(qint64 id, const QString &pin, const Actor &actor)
{
    if (!allowed(actor))
        return ErrorCode::NeedsOwner;
    if (!isValidPin(pin))
        return ErrorCode::InvalidPin;
    const auto who = user(id);
    if (!who)
        return ErrorCode::UserInactive;
    Transaction transaction(m_db);
    if (const auto stored = storePin(id, pin); !stored.ok())
        return stored;
    if (!audit(m_db, m_clock, actor, u"pin"_s, {{u"user"_s, who->name}}) || !transaction.commit())
        return ErrorCode::SaveFailed;
    return {};
}

Result<QString> AuthService::storeRecoveryCode(const QString &code)
{
    const auto secret = makeSecret(normalizedCode(code));
    const auto stored = Settings(m_db).setRaw({{u"recovery.hash"_s, QString::fromLatin1(secret.hash.toHex())},
                                               {u"recovery.salt"_s, QString::fromLatin1(secret.salt.toHex())},
                                               {u"recovery.rounds"_s, QString::number(secret.rounds)},
                                               {u"recovery.failed"_s, u"0"_s},
                                               {u"recovery.locked"_s, u"0"_s}});
    if (!stored.ok())
        return stored.error();
    return code;
}

Result<QString> AuthService::renewRecoveryCode(const Actor &actor)
{
    if (!allowed(actor))
        return ErrorCode::NeedsOwner;
    return storeRecoveryCode(newRecoveryCode());
}

Result<QString> AuthService::resetOwnerPin(const QString &code, const QString &newPin)
{
    const auto owner = ownerId();
    if (!owner)
        return ErrorCode::NeedsOwner;
    if (!isValidPin(newPin))
        return ErrorCode::InvalidPin;

    Settings settings(m_db);
    Secret secret;
    secret.hash = QByteArray::fromHex(settings.raw(u"recovery.hash"_s).toLatin1());
    secret.salt = QByteArray::fromHex(settings.raw(u"recovery.salt"_s).toLatin1());
    secret.rounds = qMax(1, settings.raw(u"recovery.rounds"_s).toInt());
    secret.failed = settings.raw(u"recovery.failed"_s).toInt();
    secret.lockedUntil = settings.raw(u"recovery.locked"_s).toLongLong();
    const auto checked = check(secret, normalizedCode(code), false, [&](const Secret &s) {
        return settings
            .setRaw({{u"recovery.failed"_s, QString::number(s.failed)},
                     {u"recovery.locked"_s, QString::number(s.lockedUntil)}})
            .ok();
    });
    if (!checked.ok())
        return checked.error();

    Transaction transaction(m_db);
    if (const auto stored = storePin(*owner, newPin); !stored.ok())
        return stored.error();
    auto renewed = storeRecoveryCode(newRecoveryCode());
    if (!renewed.ok())
        return renewed;
    if (!audit(m_db, m_clock, {*owner}, u"pin"_s, {{u"user"_s, user(*owner)->name}, {u"recovery"_s, true}})
        || !transaction.commit())
        return ErrorCode::SaveFailed;
    return renewed;
}

} // namespace ks
