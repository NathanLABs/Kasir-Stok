#include "app/backupscheduler.h"

#include "app/appcontext.h"

#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace ks {

namespace {
constexpr int kMinute = 60'000;
constexpr int kRetrySeconds = 15 * 60; // disk yang penuh tidak perlu dicoba tiap menit
}

BackupScheduler::BackupScheduler(AppContext &context) : m_context(context)
{
    m_worker.moveToThread(&m_thread);
    m_thread.setObjectName(u"cadangan"_s);
    m_thread.start(QThread::LowPriority); // penjualan didahulukan
    connect(&m_minute, &QTimer::timeout, this, &BackupScheduler::checkDay);
}

BackupScheduler::~BackupScheduler()
{
    QMetaObject::invokeMethod(&m_worker, [this] { m_thread.quit(); });
    m_thread.wait();
}

void BackupScheduler::onStart()
{
    m_minute.start(kMinute);
    // Flashdisknya bisa belum terpasang waktu cadangan tadi pagi dibuat, dan peringatannya hilang bersama aplikasi yang
    // ditutup. Jadi kalau ada folder tambahan, cadangan hari ini dibuat lagi setiap aplikasinya dibuka.
    if (m_context.isOpen() && m_context.settings().backup().extraFolder.isEmpty()) {
        const auto today = dayKey(m_context.clock().now());
        for (const auto &backup : m_context.backup().daily()) {
            if (dayKey(backup.madeAt) == today)
                m_lastDay = today;
        }
    }
    checkDay();
}

void BackupScheduler::checkDay()
{
    if (isRunning() || !m_context.isOpen() || !m_context.auth().hasOwner())
        return;
    const auto now = m_context.clock().now();
    // Jam yang dibetulkan mundur membuat m_retryAt jauh di depan, jadi menunggunya dibatasi.
    const bool waiting = m_retryAt.isValid() && now < m_retryAt && now.secsTo(m_retryAt) <= kRetrySeconds;
    if (m_lastDay == dayKey(now) || waiting)
        return;
    run();
}

void BackupScheduler::run()
{
    ++m_pending;
    const auto settings = m_context.settings().backup();
    const auto day = dayKey(m_context.clock().now());
    const auto changes = m_context.db().changeCount();
    QMetaObject::invokeMethod(&m_worker, [this, settings, day, changes] {
        const auto outcome = m_context.backup().runDaily(settings);
        QMetaObject::invokeMethod(this, [this, outcome, day, changes] { done(outcome, day, changes); });
    });
}

void BackupScheduler::copyTo(const QString &folder)
{
    ++m_pending;
    QMetaObject::invokeMethod(&m_worker, [this, folder] {
        const auto saved = m_context.backup().backupTo(folder);
        QMetaObject::invokeMethod(this, [this, saved] {
            --m_pending;
            emit copied(saved);
        });
    });
}

void BackupScheduler::done(const Result<BackupOutcome> &outcome, const QString &day, qint64 changes)
{
    --m_pending;
    const auto before = std::exchange(m_problem, outcome.ok() ? outcome.value().extraWarning : std::optional(outcome.error()));
    if (outcome.ok()) {
        m_ownFolder = outcome.value().ownFolder;
        m_lastDay = day;
        m_lastChange = changes;
        m_retryAt = {};
    } else {
        m_retryAt = m_context.clock().now().addSecs(kRetrySeconds);
        qWarning("Cadangan harian gagal: %s", qPrintable(outcome.error().detail));
    }
    emit finished();
    if (m_problem && (!before || before->code != m_problem->code)) // satu masalah cukup dikatakan sekali
        emit notice(*m_problem);
}

void BackupScheduler::waitIdle()
{
    QMetaObject::invokeMethod(&m_worker, [] {}, Qt::BlockingQueuedConnection);
    QCoreApplication::sendPostedEvents(this); // hasilnya sudah dikirim, tinggal diterima
}

void BackupScheduler::onQuit()
{
    m_minute.stop();
    waitIdle();
    if (m_closed || !wantsLastBackup())
        return;
    run();
    waitIdle();
}

bool BackupScheduler::wantsLastBackup() const
{
    // Kalau yang terakhir bermasalah, dicoba lagi: flashdisknya bisa sudah dipasang sekarang.
    return m_context.isOpen() && m_context.auth().hasOwner() && (m_context.db().changeCount() != m_lastChange || m_problem);
}

} // namespace ks
