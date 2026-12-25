#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

std::optional<QString> askHoldLabel(QWidget *parent, const QString &previous = {});

std::optional<QString> chooseHeld(QWidget *parent, AppContext &context);

} // namespace ks
