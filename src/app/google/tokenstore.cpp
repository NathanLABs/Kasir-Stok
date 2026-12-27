#include "app/google/tokenstore.h"

#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

#include <windows.h>

#include <dpapi.h>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

DATA_BLOB blobOf(const QByteArray &data)
{
    return {DWORD(data.size()), reinterpret_cast<BYTE *>(const_cast<char *>(data.constData()))};
}

QByteArray taken(DATA_BLOB &blob)
{
    const QByteArray data(reinterpret_cast<const char *>(blob.pbData), qsizetype(blob.cbData));
    SecureZeroMemory(blob.pbData, blob.cbData);
    LocalFree(blob.pbData);
    return data;
}

const QByteArray kPurpose = "KasirStok.Google.1";

QByteArray sealed(const QByteArray &plain)
{
    auto in = blobOf(plain), purpose = blobOf(kPurpose);
    DATA_BLOB out{};
    return CryptProtectData(&in, L"Kasir Stok", &purpose, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out) ? taken(out) : QByteArray();
}

QByteArray opened(const QByteArray &secret)
{
    auto in = blobOf(secret), purpose = blobOf(kPurpose);
    DATA_BLOB out{};
    return CryptUnprotectData(&in, nullptr, &purpose, nullptr, nullptr, CRYPTPROTECT_UI_FORBIDDEN, &out) ? taken(out) : QByteArray();
}

} // namespace

std::optional<GoogleAccount> TokenStore::load() const
{
    QFile file(m_file);
    if (!file.open(QIODevice::ReadOnly))
        return {};
    const auto json = QJsonDocument::fromJson(opened(file.readAll())).object();
    GoogleAccount account{json["token"_L1].toString(), json["email"_L1].toString(), QDateTime::fromString(json["since"_L1].toString(), Qt::ISODate),
                          json["client"_L1].toString()};
    if (account.refreshToken.isEmpty())
        return {};
    return account;
}

Result<void> TokenStore::save(const GoogleAccount &account) const
{
    const QJsonObject json{{u"token"_s, account.refreshToken}, {u"email"_s, account.email}, {u"since"_s, account.since.toString(Qt::ISODate)},
                           {u"client"_s, account.client}};
    const auto secret = sealed(QJsonDocument(json).toJson(QJsonDocument::Compact));
    QSaveFile file(m_file);
    if (secret.isEmpty() || !file.open(QIODevice::WriteOnly) || file.write(secret) != secret.size() || !file.commit())
        return {ErrorCode::SaveFailed, {}, u"login Google tidak bisa disimpan: "_s + file.errorString()};
    return {};
}

void TokenStore::clear() const
{
    QFile::remove(m_file);
}

} // namespace ks
