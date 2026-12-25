#pragma once

#include "core/backup.h"

#include <QObject>
#include <QThread>
#include <QTimer>

namespace ks {

class AppContext;

// Cadangan harian di belakang layar: waktu aplikasi dibuka, waktu harinya berganti, dan waktu ditutup.
class BackupScheduler : public QObject
{
    Q_OBJECT
public:
    explicit BackupScheduler(AppContext &context);
    ~BackupScheduler() override;

    void onStart();  // kalau hari ini belum ada cadangan; setelah itu harinya diperiksa tiap menit
    void onQuit();   // sekali lagi kalau perlu, dan menunggu sampai selesai
    bool wantsLastBackup() const; // ada perubahan yang belum dicadangkan, atau yang terakhir bermasalah
    void closed() { m_closed = true; } // cadangan penutupnya sudah dibuat selagi jendelanya masih terlihat
    void checkDay(); // cadangkan kalau harinya sudah berganti, atau yang terakhir gagal
    void run();      // sekarang juga
    void copyTo(const QString &folder); // salinan manual; hasilnya lewat copied()
    void databaseReopened() { m_lastChange = -1; } // hitungan perubahannya mulai lagi dari nol

    bool isRunning() const { return m_pending > 0; }
    void waitIdle();
    const std::optional<Error> &problem() const { return m_problem; } // dari cadangan yang terakhir
    const QString &ownFolder() const { return m_ownFolder; }          // lihat BackupOutcome

signals:
    void finished();
    void copied(const ks::Result<QString> &saved); // lokasi salinan manualnya
    void notice(const ks::Error &error); // gagal, atau flashdisknya tidak terpasang

private:
    void done(const Result<BackupOutcome> &outcome, const QString &day, qint64 changes);

    AppContext &m_context;
    QTimer m_minute;
    QThread m_thread;
    QObject m_worker; // tinggal di m_thread
    int m_pending = 0;
    QString m_lastDay;         // hari cadangan terakhir yang berhasil
    qint64 m_lastChange = -1;  // banyaknya perubahan yang sudah ikut dicadangkan
    QDateTime m_retryAt;
    std::optional<Error> m_problem;
    bool m_closed = false;
    QString m_ownFolder;
};

} // namespace ks
