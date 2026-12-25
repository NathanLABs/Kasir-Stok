#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

class SingleInstance;

std::unique_ptr<AppContext> openWithRecovery(const QString &dataDir, QWidget *parent);

void backupWhenQuitting(AppContext &context, SingleInstance &instance, QWidget &window);

} // namespace ks
