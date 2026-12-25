#pragma once

#include "core/reports.h"

#include <optional>

class QWidget;

namespace ks {

std::optional<QDate> askDate(QWidget *parent, const QDate &current, const QDate &latest);
std::optional<DateRange> askRange(QWidget *parent, const DateRange &current, const QDate &latest);

} // namespace ks
