#pragma once

#include <QString>

namespace ks {

// Tulis pesan ke log/kasirstok.log di folder data. Paling banyak tiga file, masing-masing berukuran terbatas.
// PIN dan nama pelanggan tidak pernah ditulis ke log.
class Logging
{
public:
    explicit Logging(const QString &dataDir, qint64 maxBytes = 1'000'000);
    ~Logging();
    Logging(const Logging &) = delete;
    Logging &operator=(const Logging &) = delete;
};

} // namespace ks
