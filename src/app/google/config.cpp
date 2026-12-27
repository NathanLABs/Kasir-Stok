#include "app/google/config.h"

#include "clientkey.h"

#include <QSslSocket>

namespace ks {

QString secureConnection()
{
    return QSslSocket::supportsSsl() ? QSslSocket::activeBackend() : QString();
}

GoogleConfig GoogleConfig::builtIn()
{
    GoogleConfig config;
    config.clientId = QString::fromLatin1(kGoogleClientId);
    config.clientSecret = QString::fromLatin1(kGoogleClientSecret);
    return config;
}

} // namespace ks
