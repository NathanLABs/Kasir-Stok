#pragma once

#include "core/auth.h"

class QWidget;

namespace ks {

// Minta PIN Pemilik untuk satu tindakan. why menjelaskan alasannya. Kosong kalau dibatalkan.
std::optional<User> askOwner(QWidget *parent, AuthService &auth, const QString &title, const QString &why);

} // namespace ks
