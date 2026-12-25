#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

QString backupSummary(const BackupInfo &info);

bool restoreBackupDialog(QWidget *parent, AppContext &context, const BackupInfo &info);

void closeAfterLostData(QWidget *parent);

} // namespace ks
