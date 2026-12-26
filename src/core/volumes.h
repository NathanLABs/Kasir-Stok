#pragma once

#include <QString>

namespace ks {

// dikenali dari nomor serinya, huruf drive bisa berganti
class Volumes
{
public:
    virtual ~Volumes() = default;
    virtual QString serialOf(const QString &path) const;
    virtual QString rootOf(const QString &serial) const;
};

} // namespace ks
