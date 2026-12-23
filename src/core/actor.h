#pragma once

#include <QtTypes>

#include <optional>

namespace ks {

// Siapa yang melakukan, dan siapa yang mengizinkan kalau tindakannya perlu PIN Pemilik.
struct Actor
{
    qint64 userId = 0;
    std::optional<qint64> approvedBy = {};
};

} // namespace ks
