#pragma once

#include "app/appcontext.h"

#include <functional>

class QWidget;

namespace ks {

// diganti di tes
struct ImportHooks
{
    std::function<QString()> chooseFile;
    std::function<void(const QString &folder)> openFolder;
};

std::optional<ImportResult> importItemsDialog(QWidget *parent, AppContext &context, const ImportHooks &hooks);

} // namespace ks
