#pragma once

#include "core/catalog.h"
#include "core/reports.h"
#include "core/settings.h"
#include "core/sheet.h"

namespace ks {

QList<SheetTable> reportTables(const ReportService &reports, const DateRange &range, const ShopInfo &shop);

// susunannya sama dengan file impor
SheetTable itemTable(const CatalogService &catalog);
QStringList itemHeaders();

} // namespace ks
