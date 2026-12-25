#pragma once

#include "core/result.h"

#include <QByteArray>
#include <QList>

namespace ks {

struct SheetText
{
    QString text;
    bool number = false;
};

struct SheetRow
{
    int line = 0; // nomor baris di Excel
    QList<SheetText> cells;
};

// .xlsx atau .csv, baris kosong dilewati
Result<QList<SheetRow>> readSheet(const QByteArray &content, const QString &fileName);

} // namespace ks
