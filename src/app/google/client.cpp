#include "app/google/client.h"

#include "app/google/http.h"

#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QRandomGenerator>
#include <QTimer>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kBusyTries = 7; // jatah Google dihitung per menit, 1+2+4+...+32 detik cukup
constexpr int kServerTries = 4;
constexpr int kNetworkTries = 2;
constexpr qsizetype kBigBody = 100'000;
constexpr int kBigTimeoutMs = 150'000; // mengisi ribuan baris bisa lama

bool isBusy(int status, const QJsonObject &error)
{
    if (status == 429)
        return true;
    const auto reason = error["errors"_L1][0]["reason"_L1].toString();
    return status == 403 && (reason == "rateLimitExceeded"_L1 || reason == "userRateLimitExceeded"_L1);
}

} // namespace

struct GoogleClient::Call
{
    QByteArray verb;
    QUrl url;
    QByteArray body;
    Done done;
    Repeat repeat = Repeat::Safe;
    int tries = 0;
    int round = 0;
    bool tokenRenewed = false;
    QPointer<QObject> owner;
};

GoogleClient::GoogleClient(const GoogleConfig &config, QNetworkAccessManager &network) : m_config(config), m_network(network) {}

GoogleClient::~GoogleClient()
{
    stopAll();
}

void GoogleClient::setLogin(const QString &refreshToken, const GoogleTokens &fresh)
{
    stopAll();
    m_refresh = refreshToken;
    m_access = fresh.access;
    m_validUntil = QDeadlineTimer(qMax(0, fresh.seconds - 60) * 1000);
}

void GoogleClient::forgetLogin()
{
    stopAll();
    m_refresh.clear();
    m_access.clear();
}

void GoogleClient::revoke(const QString &refreshToken, std::function<void(bool)> done)
{
    auto request = googleRequest(m_config.revoke);
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/x-www-form-urlencoded"_s);
    auto *reply = m_network.post(request, formOf({{u"token"_s, refreshToken}}));
    connect(reply, &QNetworkReply::finished, this, [reply, done] {
        reply->deleteLater();
        // 400 artinya memang sudah tidak berlaku
        if (const int status = answerOf(*reply).status; done)
            done(status > 0 && status < 500);
    });
}

void GoogleClient::loginLost()
{
    m_refresh.clear();
    m_access.clear();
    emit expired(); // lebih dulu, supaya yang menunggu tahu harus masuk lagi
    failWaiting({ErrorCode::GoogleExpired});
}

// permintaan yang masih jalan tidak pernah melapor lagi
void GoogleClient::stopAll()
{
    ++m_round;
    m_renewing = false;
    m_waiting.clear();
    for (const auto &reply : std::exchange(m_replies, {})) {
        if (!reply)
            continue;
        reply->disconnect(this);
        reply->abort();
        reply->deleteLater();
    }
}

void GoogleClient::call(const QByteArray &verb, const QUrl &url, const QJsonObject &body, Done done, Repeat repeat, QObject *owner)
{
    auto call = std::make_shared<Call>();
    call->verb = verb;
    call->url = url;
    if (!body.isEmpty())
        call->body = QJsonDocument(body).toJson(QJsonDocument::Compact);
    call->done = std::move(done);
    call->repeat = repeat;
    call->round = m_round;
    call->owner = owner ? owner : this;
    run(call);
}

void GoogleClient::run(const std::shared_ptr<Call> &call)
{
    if (call->round != m_round || !call->owner)
        return;
    if (m_refresh.isEmpty())
        return settle(call, ErrorCode::GoogleExpired);
    if (!m_access.isEmpty() && !m_validUntil.hasExpired())
        return send(call);
    m_waiting << call;
    if (!m_renewing)
        renew();
}

void GoogleClient::renew()
{
    m_renewing = true;
    QList<std::pair<QString, QString>> fields{{u"client_id"_s, m_config.clientId}, {u"grant_type"_s, u"refresh_token"_s}, {u"refresh_token"_s, m_refresh}};
    if (!m_config.clientSecret.isEmpty())
        fields << std::pair(u"client_secret"_s, m_config.clientSecret);
    auto request = googleRequest(m_config.token);
    request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/x-www-form-urlencoded"_s);
    auto *reply = m_network.post(request, formOf(fields));
    m_replies << reply;
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        m_replies.removeAll(reply);
        reply->deleteLater();
        m_renewing = false;
        const auto [status, body, trouble] = answerOf(*reply);
        const auto json = QJsonDocument::fromJson(body).object();
        const auto access = json["access_token"_L1].toString();
        if (status == 200 && !access.isEmpty()) {
            m_access = access;
            m_validUntil = QDeadlineTimer(qMax(30, json["expires_in"_L1].toInt() - 60) * 1000);
            if (const auto fresh = json["refresh_token"_L1].toString(); !fresh.isEmpty() && fresh != m_refresh) {
                m_refresh = fresh;
                emit renewed(fresh);
            }
            for (const auto &call : std::exchange(m_waiting, {}))
                run(call);
            return;
        }
        const auto why = json["error"_L1].toString();
        qWarning("Token Google tidak bisa diperbarui: HTTP %d %s %s", status, qPrintable(why), qPrintable(trouble));
        if (why == "invalid_grant"_L1)
            loginLost();
        else
            failWaiting({status == 0 ? ErrorCode::GoogleOffline : status == 429 || status >= 500 ? ErrorCode::GoogleBusy : ErrorCode::GoogleRefused});
    });
}

void GoogleClient::failWaiting(const Error &error)
{
    for (const auto &call : std::exchange(m_waiting, {}))
        settle(call, error);
}

void GoogleClient::send(const std::shared_ptr<Call> &call)
{
    ++call->tries;
    auto request = googleRequest(call->url);
    request.setRawHeader("Authorization", "Bearer " + m_access.toLatin1());
    if (!call->body.isEmpty())
        request.setHeader(QNetworkRequest::ContentTypeHeader, u"application/json; charset=utf-8"_s);
    if (call->body.size() > kBigBody)
        request.setTransferTimeout(kBigTimeoutMs);
    auto *reply = m_network.sendCustomRequest(request, call->verb, call->body);
    m_replies << reply;
    connect(call->owner, &QObject::destroyed, reply, &QNetworkReply::abort);
    connect(reply, &QNetworkReply::finished, this, [this, reply, call, token = m_access] {
        m_replies.removeAll(reply);
        reply->deleteLater();
        if (!call->owner)
            return;
        const auto [status, body, trouble] = answerOf(*reply);
        QJsonParseError parsed;
        const auto json = QJsonDocument::fromJson(body, &parsed).object();
        if (status >= 200 && status < 300 && (body.isEmpty() || parsed.error == QJsonParseError::NoError))
            return settle(call, json);

        if (status == 401 && !call->tokenRenewed) {
            call->tokenRenewed = true;
            if (token == m_access)
                m_access.clear();
            return run(call);
        }
        if (status == 401) {
            if (token == m_access)
                loginLost();
            return settle(call, ErrorCode::GoogleExpired);
        }
        const auto error = json["error"_L1].toObject();
        const bool busy = isBusy(status, error), server = status >= 500 || (status >= 200 && status < 300);
        const int allowed = busy ? kBusyTries : call->repeat == Repeat::Never ? 1 : server ? kServerTries : status == 0 ? kNetworkTries : 1;
        if (call->tries < allowed) {
            const int wait = m_pace * (1 << (call->tries - 1)) + QRandomGenerator::global()->bounded(m_pace + 1);
            return QTimer::singleShot(wait, this, [this, call] { run(call); });
        }
        const auto code = status == 0 ? ErrorCode::GoogleOffline : busy || server ? ErrorCode::GoogleBusy : status == 404 ? ErrorCode::GoogleGone
                        : ErrorCode::GoogleRefused;
        settle(call, Error{code, {}, u"HTTP %1 %2 %3%4"_s.arg(status).arg(error["status"_L1].toString(), error["message"_L1].toString().left(300), status == 0 ? trouble : QString())});
    });
}

void GoogleClient::settle(const std::shared_ptr<Call> &call, const Result<QJsonObject> &result)
{
    if (!result.ok() && !result.error().detail.isEmpty())
        qWarning("Google: %s", qPrintable(result.error().detail));
    if (auto done = std::exchange(call->done, {}))
        done(result);
}

} // namespace ks
