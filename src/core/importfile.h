#pragma once

#include "core/result.h"

#include <QByteArray>
#include <QList>

namespace ks {

struct SheetText
{
    QString text;
    bool number = false;
    bool date = false;
};

struct SheetRow
{
    int line = 0; // nomor baris di Excel
    QList<SheetText> cells;
};

struct SheetInfo
{
    QString name;
    int others = 0; // lembar lain yang tidak dibaca
};

// .xlsx atau .csv, baris kosong dilewati
Result<QList<SheetRow>> readSheet(const QByteArray &content, const QString &fileName, SheetInfo *info = nullptr);

} // namespace ks
