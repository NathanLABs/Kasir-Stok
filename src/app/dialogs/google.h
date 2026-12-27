#pragma once

#include "core/sheet.h"

class QWidget;

namespace ks {

class AppContext;

bool signInToGoogle(QWidget *parent, AppContext &context);
void sendToGoogle(QWidget *parent, AppContext &context, const QString &title, const QList<SheetTable> &tables);

} // namespace ks
