#pragma once

#include <QDateTime>
#include <QString>

namespace ks {

// di tes diganti jam palsu
class Clock
{
public:
    virtual ~Clock() = default;
    virtual QDateTime now() const { return QDateTime::currentDateTime(); }
};

QString dayKey(const QDateTime &time);
qint64 toStored(const QDateTime &time);
QDateTime fromStored(qint64 milliseconds);

} // namespace ks
