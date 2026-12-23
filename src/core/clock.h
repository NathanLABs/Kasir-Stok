#pragma once

#include <QDateTime>
#include <QString>

namespace ks {

// Sumber waktu. Tes menggantinya dengan jam yang bisa diatur.
class Clock
{
public:
    virtual ~Clock() = default;
    virtual QDateTime now() const { return QDateTime::currentDateTime(); }
};

QString dayKey(const QDateTime &time);     // tanggal menurut waktu komputer: "2026-12-23"
qint64 toStored(const QDateTime &time);    // milidetik UTC untuk disimpan
QDateTime fromStored(qint64 milliseconds); // kembali ke waktu komputer

} // namespace ks
