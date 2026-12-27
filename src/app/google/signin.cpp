#include "app/google/signin.h"

#include "app/google/http.h"
#include "core/crypto.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDesktopServices>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QTcpServer>
#include <QTcpSocket>
#include <QUrlQuery>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kFiveMinutes = 5 * 60 * 1000;
constexpr int kPatienceMs = 10'000;
constexpr qsizetype kLongestRequest = 16 * 1024;

struct PageText
{
    Q_DECLARE_TR_FUNCTIONS(GooglePage)
};

QString urlSafe(const QByteArray &data)
{
    return QString::fromLatin1(data.toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals));
}

void answer(QTcpSocket *socket, const QByteArray &status, const QString &title, const QString &text, const QString &more = {})
{
    const auto html = uR"(<!doctype html><html><head><meta charset="utf-8"><meta name="viewport" content="width=device-width"><title>Kasir Stok</title>
<style>body{margin:0;min-height:100vh;display:grid;place-items:center;background:#e6eee9;color:#17332b;font:17px/1.5 'Segoe UI',sans-serif}
main{background:#fff;border-radius:26px;padding:34px 40px;max-width:420px}h1{margin:0 0 8px;font-size:24px}p{margin:0 0 10px}a{color:#1e6148}</style></head>
<body><main><h1>%1</h1><p>%2</p>%3</main></body></html>)"_s.arg(title.toHtmlEscaped(), text.toHtmlEscaped(), more).toUtf8();
    socket->write("HTTP/1.1 " + status + "\r\nContent-Type: text/html; charset=utf-8\r\nContent-Length: " + QByteArray::number(html.size())
                  + "\r\nCache-Control: no-store\r\nContent-Security-Policy: default-src 'none'; style-src 'unsafe-inline'\r\nConnection: close\r\n\r\n" + html);
    socket->disconnectFromHost();
}

} // namespace

GoogleSignIn::GoogleSignIn(const GoogleConfig &config, QNetworkAccessManager &network)
    : m_config(config), m_network(network), m_open([](const QUrl &url) { return QDesktopServices::openUrl(url); })
{
    m_limit.setSingleShot(true);
    m_limit.setInterval(kFiveMinutes);
    connect(&m_limit, &QTimer::timeout, this, [this] { finish(Error{ErrorCode::GoogleTooSlow}); });
}

GoogleSignIn::~GoogleSignIn()
{
    stop();
}

void GoogleSignIn::start()
{
    stop();
    m_running = true;
    m_limit.start();
    m_server = new QTcpServer(this);
    if (!m_server->listen(QHostAddress::LocalHost)) {
        const auto why = m_server->errorString();
        return finish(Error{ErrorCode::GoogleOffline, {}, u"alamat lokal tidak bisa dibuka: "_s + why});
    }
    connect(m_server, &QTcpServer::newConnection, this, &GoogleSignIn::welcome);
    m_verifier = urlSafe(randomBytes(48));
    m_state = urlSafe(randomBytes(24));
    m_redirect = u"http://127.0.0.1:%1"_s.arg(m_server->serverPort());
    m_address = m_config.authorize;
    m_address.setQuery(QString::fromLatin1(formOf({{u"client_id"_s, m_config.clientId},
                                                   {u"redirect_uri"_s, m_redirect},
                                                   {u"response_type"_s, u"code"_s},
                                                   {u"scope"_s, QString::fromLatin1(kGoogleScope)},
                                                   {u"code_challenge"_s, urlSafe(QCryptographicHash::hash(m_verifier.toLatin1(), QCryptographicHash::Sha256))},
                                                   {u"code_challenge_method"_s, u"S256"_s},
                                                   {u"state"_s, m_state},
                                                   {u"access_type"_s, u"offline"_s},
                                                   {u"prompt"_s, u"select_account consent"_s}})),
                       QUrl::StrictMode);
    openAgain();
}

void GoogleSignIn::openAgain()
{
    if (m_running && m_server && !m_open(m_address))
        qWarning("Browser tidak bisa dibuka");
}

void GoogleSignIn::welcome()
{
    while (auto *socket = m_server ? m_server->nextPendingConnection() : nullptr) {
        socket->setParent(this);
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
        // browser sering membuka sambungan cadangan yang tidak dipakai
        QTimer::singleShot(kPatienceMs, socket, [socket] { socket->abort(); });
        if (socket->bytesAvailable() > 0)
            read(socket);
    }
}

void GoogleSignIn::read(QTcpSocket *socket)
{
    const auto request = socket->peek(kLongestRequest);
    if (!request.contains("\r\n\r\n")) {
        if (request.size() >= kLongestRequest)
            socket->abort();
        return;
    }
    socket->disconnect(this);
    socket->readAll();
    const auto line = QString::fromLatin1(request.first(request.indexOf("\r\n"))).split(u' ');
    const QUrl url(u"http://127.0.0.1"_s + line.value(1), QUrl::StrictMode);
    const QUrlQuery query(url);
    const auto value = [&query](const QString &name) { return query.queryItemValue(name, QUrl::FullyDecoded); };
    if (line.value(0) != "GET"_L1 || url.path().size() > 1 || !query.hasQueryItem(u"state"_s))
        return answer(socket, "404 Not Found", PageText::tr("Tidak ada apa-apa di sini"), {});
    if (!m_server || !sameSecret(value(u"state"_s).toUtf8(), m_state.toUtf8()))
        return answer(socket, "400 Bad Request", PageText::tr("Halaman ini sudah tidak berlaku"), PageText::tr("Ulangi login-nya dari Kasir Stok."));
    const auto code = value(u"code"_s);
    if (code.isEmpty()) {
        const auto why = value(u"error"_s);
        answer(socket, "200 OK", PageText::tr("Login dibatalkan"), PageText::tr("Tutup halaman ini, lalu kembali ke Kasir Stok."));
        return finish(why == "access_denied"_L1 ? Error{ErrorCode::GoogleCancelled} : Error{ErrorCode::GoogleRefused, {}, u"login ditolak: "_s + why.left(60)});
    }
    const auto leave = u"<a href=\"https://accounts.google.com/Logout\">%1</a>"_s.arg(PageText::tr("keluar dari Google di browser ini").toHtmlEscaped());
    answer(socket, "200 OK", PageText::tr("Kembali ke Kasir Stok"), PageText::tr("Login Google-nya sudah diterima. Halaman ini boleh ditutup."),
           u"<p>%1</p>"_s.arg(PageText::tr("Kalau komputer ini dipakai kasir juga, %1, supaya email dan laporanmu tidak bisa dibuka orang lain. Kasir Stok tetap bisa mengirim laporan.").toHtmlEscaped().arg(leave)));
    delete m_server;
    exchange(code);
}

void GoogleSignIn::exchange(const QString &code)
{
    QList<std::pair<QString, QString>> fields{{u"client_id"_s, m_config.clientId},   {u"code"_s, code},
                                              {u"code_verifier"_s, m_verifier},      {u"grant_type"_s, u"authorization_code"_s},
                                              {u"redirect_uri"_s, m_redirect}};
    if (!m_config.clientSecret.isEmpty())
        fields << std::pair(u"client_secret"_s, m_config.clientSecret);
    auto request = googleRequest(m_config.token);
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/x-www-form-urlencoded"_s);
    m_reply = m_network.post(request, formOf(fields));
    connect(m_reply, &QNetworkReply::finished, this, [this, reply = m_reply.data()] {
        reply->deleteLater();
        const auto [status, body, trouble] = answerOf(*reply);
        const auto json = QJsonDocument::fromJson(body).object();
        if (status == 0)
            return finish(Error{ErrorCode::GoogleOffline, {}, trouble});
        const GoogleTokens tokens{json["access_token"_L1].toString(), json["refresh_token"_L1].toString(), json["expires_in"_L1].toInt()};
        if (status != 200 || tokens.access.isEmpty() || tokens.refresh.isEmpty())
            return finish(Error{status >= 500 ? ErrorCode::GoogleBusy : ErrorCode::GoogleRefused, {}, u"token ditolak: HTTP %1 %2"_s.arg(status).arg(json["error"_L1].toString())});
        if (!json["scope"_L1].toString().split(u' ').contains(QString::fromLatin1(kGoogleScope)))
            return finish(Error{ErrorCode::GoogleNotAllowed});
        finish({}, tokens);
    });
}

void GoogleSignIn::cancel()
{
    if (m_running)
        finish(Error{ErrorCode::GoogleCancelled});
}

void GoogleSignIn::finish(const std::optional<Error> &error, const GoogleTokens &tokens)
{
    stop();
    if (error) {
        if (!error->detail.isEmpty())
            qWarning("Login Google gagal: %s", qPrintable(error->detail));
        emit failed(*error);
    } else {
        emit succeeded(tokens);
    }
}

void GoogleSignIn::stop()
{
    m_running = false;
    m_limit.stop();
    if (m_server)
        m_server->deleteLater();
    m_server.clear();
    if (auto *reply = std::exchange(m_reply, nullptr).data()) {
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
    m_verifier.clear();
    m_state.clear();
}

} // namespace ks
