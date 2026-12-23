#pragma once

#include <QString>

namespace ks {

// Mengenali flashdisk dari nomor serinya, karena huruf drivenya bisa berubah setiap dipasang.
class Volumes
{
public:
    virtual ~Volumes() = default;
    virtual QString serialOf(const QString &path) const;  // "1A2B-3C4D", kosong untuk folder jaringan
    virtual QString rootOf(const QString &serial) const; // "E:/", kosong kalau tidak terpasang
};

} // namespace ks
