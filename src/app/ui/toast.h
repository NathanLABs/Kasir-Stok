#pragma once

#include <QString>

class QWidget;

namespace ks {

// Pesan singkat di bawah jendela yang hilang sendiri. Pesan baru menggantikan yang lama.
void toast(QWidget *anywhere, const QString &text);

} // namespace ks
