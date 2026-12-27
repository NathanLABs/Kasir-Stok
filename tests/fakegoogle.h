#pragma once

#include "app/google/config.h"

#include <QDateTime>
#include <QHash>
#include <QJsonObject>
#include <QMap>
#include <QNetworkAccessManager>
#include <QTcpServer>
#include <QUrlQuery>

#include <functional>

class QTcpSocket;

// Google tiruan di 127.0.0.1, untuk tes
class FakeGoogle : public QObject
{
public:
    struct Sheet
    {
        int id = 0;
        QString title;
        int rows = 1000;
        int columns = 26;
        int frozen = 0;
        QMap<std::pair<int, int>, QJsonObject> cells; // {baris, kolom} -> CellData
        QMap<int, int> widths;

        QJsonValue value(int row, int column) const;
        QString text(int row, int column) const { return value(row, column).toString(); }
        double number(int row, int column) const { return value(row, column).toDouble(); }
        QString pattern(int row, int column) const;
        int lastRow() const;
    };
    struct File
    {
        QString title;
        QString owner;
        QString locale;
        QList<Sheet> sheets;
        bool trashed = false;
        bool locked = false;
        QDateTime created;

        const Sheet *sheet(const QString &title) const;
    };
    struct Request
    {
        QByteArray verb;
        QString path;
        QUrlQuery query;
        QByteArray body;
        QHash<QByteArray, QByteArray> headers;

        QJsonObject json() const;
        QUrlQuery form() const;
    };
    struct Trouble
    {
        int status = 0; // 0 = sambungannya diputus
        QByteArray body;
        int times = 1;
        QString path; // sebagian alamatnya, kosong = semua
        int skip = 0;
        bool applied = false; // sudah diproses, hanya jawabannya yang hilang
    };
    enum class Consent { Allow, Deny, WithoutPermission, Nothing };

    FakeGoogle();
    ~FakeGoogle() override;

    ks::GoogleConfig config() const;
    void disconnectInternet() { m_offline = true; }
    void connectInternet() { m_offline = false; }
    void turnOff() { m_server.close(); }
    void turnOn();
    void revokeEverything() { m_refresh.clear(); m_access.clear(); }
    void expireAccess() { m_access.clear(); }
    QString signedInAs(const QString &email); // refresh token yang sudah jadi

    // yang dilakukan orang di halaman login
    bool browse(const QUrl &address);
    QList<QUrl> opened;

    int count(const QString &path) const;
    File *only();

    Consent consent = Consent::Allow;
    QString account = QStringLiteral("berkah@example.com");
    bool secretNeeded = true;
    bool localeRefused = false;
    bool driveOff = false;
    bool rotateRefresh = false;
    int delayMs = 0;
    std::function<QDateTime()> time = QDateTime::currentDateTimeUtc;
    QList<Trouble> troubles;
    QList<Request> requests;
    QMap<QString, File> files;
    QByteArray lastPage;
    qsizetype biggestBody = 0;

private:
    struct Code
    {
        QString challenge, redirect, account, scope;
    };

    void welcome();
    void read(QTcpSocket *socket);
    void answer(QTcpSocket *socket, const Request &request);
    std::pair<int, QJsonObject> reply(const Request &request);
    std::pair<int, QJsonObject> token(const QUrlQuery &form);
    std::pair<int, QJsonObject> spreadsheets(const Request &request, const QString &account);
    static QString apply(File &file, const QJsonObject &request);
    QJsonArray search(const QString &query, const QString &account) const;

    QTcpServer m_server;
    quint16 m_port = 0;
    bool m_offline = false;
    int m_next = 1;
    QHash<QString, Code> m_codes;
    QHash<QString, QString> m_refresh, m_access;
    QNetworkAccessManager m_browser;
};
