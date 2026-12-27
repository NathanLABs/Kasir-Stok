#pragma once

#include "app/google/config.h"
#include "app/google/signin.h"
#include "core/result.h"

#include <QDeadlineTimer>
#include <QJsonObject>
#include <QObject>
#include <QPointer>

#include <functional>
#include <memory>

class QNetworkAccessManager;
class QNetworkReply;

namespace ks {

// permintaan ke Google: token diperbarui sendiri, gangguan sebentar dicoba lagi
class GoogleClient : public QObject
{
    Q_OBJECT
public:
    using Done = std::function<void(const Result<QJsonObject> &)>;
    enum class Repeat { Safe, Never }; // Never: membuat file, jangan sampai jadi dua

    GoogleClient(const GoogleConfig &config, QNetworkAccessManager &network);
    ~GoogleClient() override;

    void setLogin(const QString &refreshToken, const GoogleTokens &fresh = {});
    void forgetLogin();
    void revoke(const QString &refreshToken, std::function<void(bool reached)> done = {});
    bool hasLogin() const { return !m_refresh.isEmpty(); }
    void setPace(int ms) { m_pace = ms; }

    // owner hilang = permintaannya dibatalkan
    void call(const QByteArray &verb, const QUrl &url, const QJsonObject &body, Done done, Repeat repeat = Repeat::Safe, QObject *owner = nullptr);
    void stopAll();

signals:
    void expired();
    void renewed(const QString &refreshToken);

private:
    struct Call;
    void run(const std::shared_ptr<Call> &call);
    void send(const std::shared_ptr<Call> &call);
    void renew();
    void loginLost();
    void settle(const std::shared_ptr<Call> &call, const Result<QJsonObject> &result);
    void failWaiting(const Error &error);

    const GoogleConfig m_config;
    QNetworkAccessManager &m_network;
    QString m_refresh, m_access;
    QDeadlineTimer m_validUntil;
    QList<std::shared_ptr<Call>> m_waiting;
    QList<QPointer<QNetworkReply>> m_replies;
    int m_pace = 1000;
    int m_round = 0;
    bool m_renewing = false;
};

} // namespace ks
