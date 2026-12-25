#pragma once

#include <QDate>

#include <optional>

class QWidget;

namespace ks {

std::optional<QDate> askDate(QWidget *parent, const QDate &current, const QDate &latest);

} // namespace ks
