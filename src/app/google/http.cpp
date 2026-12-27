#include "app/google/http.h"

#include <QNetworkReply>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace ks {

namespace {
constexpr int kTimeoutMs = 45'000;
}

QByteArray formOf(const QList<std::pair<QString, QString>> &fields)
{
    QByteArrayList parts;
    for (const auto &[name, value] : fields)
        parts << QUrl::toPercentEncoding(name) + '=' + QUrl::toPercentEncoding(value);
    return parts.join('&');
}

QNetworkRequest googleRequest(const QUrl &url)
{
    QNetworkRequest request(url);
    request.setHeader(QNetworkRequest::UserAgentHeader, u"KasirStok"_s);
    request.setAttribute(QNetworkRequest::RedirectPolicyAttribute, QNetworkRequest::ManualRedirectPolicy);
    request.setAttribute(QNetworkRequest::CookieLoadControlAttribute, QNetworkRequest::Manual);
    request.setAttribute(QNetworkRequest::CookieSaveControlAttribute, QNetworkRequest::Manual);
    request.setTransferTimeout(kTimeoutMs);
    return request;
}

HttpAnswer answerOf(QNetworkReply &reply)
{
    return {reply.attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt(), reply.readAll(), reply.error() == QNetworkReply::NoError ? QString() : reply.errorString()};
}

} // namespace ks
