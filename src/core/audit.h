#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"

#include <QJsonObject>

namespace ks {

bool audit(Database &db, const Clock &clock, const Actor &actor, const QString &action, const QJsonObject &detail);

} // namespace ks
