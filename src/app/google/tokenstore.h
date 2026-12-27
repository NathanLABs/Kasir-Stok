#pragma once

#include "core/result.h"

#include <QDateTime>
#include <QString>

namespace ks {

struct GoogleAccount
{
    QString refreshToken;
    QString email; // boleh kosong
    QDateTime since;
    QString client; // token hanya berlaku untuk pendaftaran yang membuatnya
};

// dikunci untuk akun Windows ini, dan tidak ikut cadangan
class TokenStore
{
public:
    explicit TokenStore(const QString &file) : m_file(file) {}

    std::optional<GoogleAccount> load() const;
    Result<void> save(const GoogleAccount &account) const;
    void clear() const;

private:
    const QString m_file;
};

} // namespace ks
