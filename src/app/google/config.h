#pragma once

#include <QString>
#include <QUrl>

namespace ks {

using namespace Qt::StringLiterals;

struct GoogleConfig
{
    QString clientId;
    QString clientSecret;
    QUrl authorize{u"https://accounts.google.com/o/oauth2/v2/auth"_s};
    QUrl token{u"https://oauth2.googleapis.com/token"_s};
    QUrl revoke{u"https://oauth2.googleapis.com/revoke"_s};
    QUrl sheets{u"https://sheets.googleapis.com/v4/spreadsheets"_s};
    QUrl drive{u"https://www.googleapis.com/drive/v3"_s};
    bool systemProxy = true;

    bool isAvailable() const { return !clientId.isEmpty(); }
    static GoogleConfig builtIn();
};

QString secureConnection(); // nama TLS yang terpasang, kosong = tidak ada

// hanya file yang dibuat Kasir Stok sendiri
inline constexpr char kGoogleScope[] = "https://www.googleapis.com/auth/drive.file";

} // namespace ks
