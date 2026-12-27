#pragma once

#include "core/errors.h"

#include <QList>
#include <QNetworkRequest>

#include <optional>

class QNetworkReply;

namespace ks {

// QUrlQuery membiarkan tanda +, padahal di isian formulir artinya spasi
QByteArray formOf(const QList<std::pair<QString, QString>> &fields);
QNetworkRequest googleRequest(const QUrl &url);

struct HttpAnswer
{
    int status = 0; // 0 = tidak sampai
    QByteArray body;
    QString trouble;
};
HttpAnswer answerOf(QNetworkReply &reply);

} // namespace ks
