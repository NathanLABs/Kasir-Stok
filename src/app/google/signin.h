#pragma once

#include "app/google/config.h"
#include "core/errors.h"

#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>

class QNetworkAccessManager;
class QNetworkReply;
class QTcpServer;
class QTcpSocket;

namespace ks {

struct GoogleTokens
{
    QString access;
    QString refresh;
    int seconds = 0;
};

// login di browser, jawabannya diterima di 127.0.0.1
class GoogleSignIn : public QObject
{
    Q_OBJECT
public:
    using Browser = std::function<bool(const QUrl &)>;

    GoogleSignIn(const GoogleConfig &config, QNetworkAccessManager &network);
    ~GoogleSignIn() override;

    void setBrowser(Browser open) { m_open = std::move(open); }
    void setTimeLimit(int ms) { m_limit.setInterval(ms); }

    void start();
    void openAgain();
    void cancel();
    void stop(); // tanpa melapor
    bool isRunning() const { return m_running; }
    const QUrl &address() const { return m_address; }

signals:
    void succeeded(const ks::GoogleTokens &tokens);
    void failed(const ks::Error &error);

private:
    void welcome();
    void read(QTcpSocket *socket);
    void exchange(const QString &code);
    void finish(const std::optional<Error> &error, const GoogleTokens &tokens = {});

    const GoogleConfig m_config;
    QNetworkAccessManager &m_network;
    Browser m_open;
    QTimer m_limit;
    QPointer<QTcpServer> m_server;
    QPointer<QNetworkReply> m_reply;
    QUrl m_address;
    QString m_verifier, m_state, m_redirect;
    bool m_running = false;
};

} // namespace ks
