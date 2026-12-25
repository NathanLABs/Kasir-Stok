#pragma once

#include "core/result.h"
#include "core/sheet.h"

namespace ks {

struct CsvStyle
{
    QChar separator = u';';
    QChar decimal = u',';
};

QByteArray toCsv(const SheetTable &table, const CsvStyle &style);
QByteArray toHtml(const QString &title, const QList<SheetTable> &tables, const QString &language);
Result<QByteArray> toXlsx(const QList<SheetTable> &tables);
Result<QByteArray> toOds(const QList<SheetTable> &tables);

QString cellText(const Cell &cell, const QString &language); // untuk dibaca orang

} // namespace ks
