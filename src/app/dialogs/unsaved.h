#pragma once

#include <QString>

class QWidget;

namespace ks {

enum class Unsaved { Save, Discard, Stay };

// Ditanyakan sebelum meninggalkan formulir yang sudah diubah.
Unsaved askUnsaved(QWidget *parent, const QString &question);

} // namespace ks
