#pragma once

#include <QString>

namespace ks {

// dikenali dari nomor serinya, huruf drive suka ganti
class Volumes
{
public:
    virtual ~Volumes() = default;
    virtual QString serialOf(const QString &path) const;
    virtual QString rootOf(const QString &serial) const;
};

} // namespace ks
