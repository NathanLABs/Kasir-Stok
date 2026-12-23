#include "app/logging.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QMutex>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

QMutex g_mutex;
QFile g_file;
qint64 g_limit = 0;
QtMessageHandler g_previous = nullptr;

void rotate()
{
    const QString base = g_file.fileName().chopped(4); // tanpa ".log"
    g_file.close();
    QFile::remove(base + u".2.log"_s);
    QFile::rename(base + u".1.log"_s, base + u".2.log"_s);
    QFile::rename(base + u".log"_s, base + u".1.log"_s);
    (void)g_file.open(QIODevice::WriteOnly | QIODevice::Append);
}

void handler(QtMsgType type, const QMessageLogContext &context, const QString &message)
{
    {
        const QMutexLocker lock(&g_mutex);
        if (g_file.isOpen()) {
            static constexpr const char *names[] = {"DEBUG", "WARN", "CRIT", "FATAL", "INFO"};
            if (g_file.size() >= g_limit)
                rotate();
            g_file.write(QDateTime::currentDateTime().toString(Qt::ISODate).toUtf8() + ' ' + names[type] + ' '
                         + message.toUtf8() + '\n');
            g_file.flush();
        }
    }
    if (g_previous)
        g_previous(type, context, message);
}

} // namespace

Logging::Logging(const QString &dataDir, qint64 maxBytes)
{
    const QDir folder(QDir(dataDir).filePath(u"log"_s));
    folder.mkpath(u"."_s);
    {
        const QMutexLocker lock(&g_mutex);
        g_limit = maxBytes;
        g_file.setFileName(folder.filePath(u"kasirstok.log"_s));
        (void)g_file.open(QIODevice::WriteOnly | QIODevice::Append); // tanpa log, aplikasi tetap berjalan
    }
    g_previous = qInstallMessageHandler(handler);
}

Logging::~Logging()
{
    qInstallMessageHandler(g_previous);
    const QMutexLocker lock(&g_mutex);
    g_file.close();
}

} // namespace ks
