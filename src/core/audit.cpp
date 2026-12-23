#include "core/audit.h"

#include <QJsonDocument>

using namespace Qt::StringLiterals;

namespace ks {

bool audit(Database &db, const Clock &clock, const Actor &actor, const QString &action, const QJsonObject &detail)
{
    const auto json = QString::fromUtf8(QJsonDocument(detail).toJson(QJsonDocument::Compact));
    return Query(db, u"INSERT INTO audit_log(at, user_id, approved_by, action, detail) VALUES (?, ?, ?, ?, ?)"_s,
                 {toStored(clock.now()), actor.userId, orNull(actor.approvedBy), action, json})
        .ok();
}

} // namespace ks
