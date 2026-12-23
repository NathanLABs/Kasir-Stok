#include "core/clock.h"

namespace ks {

QString dayKey(const QDateTime &time)
{
    return time.toLocalTime().date().toString(Qt::ISODate);
}

qint64 toStored(const QDateTime &time)
{
    return time.toMSecsSinceEpoch();
}

QDateTime fromStored(qint64 milliseconds)
{
    return QDateTime::fromMSecsSinceEpoch(milliseconds);
}

} // namespace ks
