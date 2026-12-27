#include "app/google/notes.h"

#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

QString keyOf(const QDate &month)
{
    return month.toString(u"yyyy-MM"_s);
}

QDate monthOf(const QString &key)
{
    return QDate::fromString(key + u"-01"_s, Qt::ISODate);
}

QDateTime timeOf(const QJsonValue &value)
{
    return QDateTime::fromString(value.toString(), Qt::ISODateWithMs);
}

QString textOf(const QDateTime &time)
{
    return time.toString(Qt::ISODateWithMs);
}

} // namespace

GoogleNotes GoogleNotes::load(const QString &path)
{
    GoogleNotes notes;
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        return notes;
    const auto json = QJsonDocument::fromJson(file.readAll()).object();
    notes.data = {json["firstAt"_L1].toInteger(), json["lastId"_L1].toInteger(), json["lastAt"_L1].toInteger()};
    notes.seen = timeOf(json["seen"_L1]);
    notes.last = timeOf(json["last"_L1]);
    notes.lastFile = json["lastFile"_L1].toString();
    for (const auto &key : json["waiting"_L1].toArray()) {
        if (const auto month = monthOf(key.toString()); month.isValid())
            notes.waiting << month;
    }
    const auto files = json["files"_L1].toObject(), creating = json["creating"_L1].toObject();
    for (auto it = files.begin(); it != files.end(); ++it) {
        if (const auto month = monthOf(it.key()); month.isValid())
            notes.files[month] = it.value().toString();
    }
    for (auto it = creating.begin(); it != creating.end(); ++it) {
        if (const auto month = monthOf(it.key()); month.isValid())
            notes.creating[month] = timeOf(it.value());
    }
    return notes;
}

void GoogleNotes::save(const QString &path) const
{
    QJsonArray months;
    for (const auto &month : waiting)
        months << keyOf(month);
    QJsonObject sent, started;
    for (auto it = files.begin(); it != files.end(); ++it)
        sent[keyOf(it.key())] = it.value();
    for (auto it = creating.begin(); it != creating.end(); ++it)
        started[keyOf(it.key())] = textOf(it.value());
    const QJsonObject json{{u"firstAt"_s, data.firstAt}, {u"lastId"_s, data.lastId}, {u"lastAt"_s, data.lastAt},   {u"seen"_s, textOf(seen)},
                           {u"last"_s, textOf(last)},    {u"lastFile"_s, lastFile},  {u"waiting"_s, months},       {u"files"_s, sent},
                           {u"creating"_s, started}};
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly) || file.write(QJsonDocument(json).toJson()) < 0 || !file.commit())
        qWarning("Catatan kiriman Google tidak bisa disimpan: %s", qPrintable(file.errorString()));
}

} // namespace ks
