#pragma once

#include "core/backup.h"

#include <QObject>
#include <QThread>
#include <QTimer>

namespace ks {

class AppContext;

class BackupScheduler : public QObject
{
    Q_OBJECT
public:
    explicit BackupScheduler(AppContext &context);
    ~BackupScheduler() override;

    void onStart();
    void onQuit();
    bool wantsLastBackup() const;
    void closed() { m_closed = true; }
    void checkDay();
    void run();
    void copyTo(const QString &folder);
    void databaseReopened() { m_lastChange = -1; }

    bool isRunning() const { return m_pending > 0; }
    void waitIdle();
    const std::optional<Error> &problem() const { return m_problem; }
    const QString &ownFolder() const { return m_ownFolder; }

signals:
    void finished();
    void copied(const ks::Result<QString> &saved);
    void notice(const ks::Error &error);

private:
    void done(const Result<BackupOutcome> &outcome, const QString &day, qint64 changes);

    AppContext &m_context;
    QTimer m_minute;
    QThread m_thread;
    QObject m_worker;
    int m_pending = 0;
    QString m_lastDay;
    qint64 m_lastChange = -1;
    QDateTime m_retryAt;
    std::optional<Error> m_problem;
    bool m_closed = false;
    QString m_ownFolder;
};

} // namespace ks
