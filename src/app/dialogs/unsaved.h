#pragma once

#include <QString>

class QWidget;

namespace ks {

enum class Unsaved { Save, Discard, Stay };

Unsaved askUnsaved(QWidget *parent, const QString &question);

} // namespace ks
