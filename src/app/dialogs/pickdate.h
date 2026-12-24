#pragma once

#include <QDate>

#include <optional>

class QWidget;

namespace ks {

// Kalender. Tanggal setelah latest tidak bisa dipilih.
std::optional<QDate> askDate(QWidget *parent, const QDate &current, const QDate &latest);

} // namespace ks
