#pragma once

#include "core/money.h"

#include <QDate>
#include <QString>
#include <QStringList>

namespace ks {

struct Cell
{
    enum class Kind { Empty, Text, Count, Money, Quantity, Date, Time };

    Kind kind = Kind::Empty;
    QString text;
    qint64 number = 0;

    static Cell of(const QString &text) { return {Kind::Text, text}; }
    static Cell count(qint64 number) { return {Kind::Count, {}, number}; }
    static Cell money(Rupiah amount) { return {Kind::Money, {}, amount}; }
    static Cell quantity(Milli qty) { return {Kind::Quantity, {}, qty}; }
    static Cell day(const QDate &date) { return {Kind::Date, {}, date.toJulianDay()}; }
    static Cell time(const QTime &time) { return {Kind::Time, {}, time.msecsSinceStartOfDay() / 1000}; }

    QDate date() const { return QDate::fromJulianDay(number); }
    QTime clock() const { return QTime::fromMSecsSinceStartOfDay(int(number * 1000)); }
};

struct SheetTable
{
    QString name;
    QStringList headers;
    QList<QList<Cell>> rows;
};

} // namespace ks
