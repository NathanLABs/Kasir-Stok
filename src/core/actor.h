#pragma once

#include <QtTypes>

#include <optional>

namespace ks {

struct Actor
{
    qint64 userId = 0;
    std::optional<qint64> approvedBy = {};
};

} // namespace ks
