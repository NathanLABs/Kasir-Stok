#pragma once

#include "core/auth.h"

class QWidget;

namespace ks {

std::optional<User> askOwner(QWidget *parent, AuthService &auth, const QString &title, const QString &why);

} // namespace ks
