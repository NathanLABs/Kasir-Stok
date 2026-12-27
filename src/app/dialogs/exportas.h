#pragma once

#include "app/export/exporter.h"

class QWidget;

namespace ks {

struct ExportChoice
{
    FileFormat format = FileFormat::Pdf;
    int table = 0; // hanya untuk CSV
    bool google = false;
};

std::optional<ExportChoice> askExport(QWidget *parent, const QString &title, const QStringList &tableNames, bool google = false);

} // namespace ks
