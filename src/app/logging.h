#pragma once

#include <QString>

namespace ks {

// maksimal 3 file. jangan catat PIN atau nama pelanggan
class Logging
{
public:
    explicit Logging(const QString &dataDir, qint64 maxBytes = 1'000'000);
    ~Logging();
    Logging(const Logging &) = delete;
    Logging &operator=(const Logging &) = delete;
};

} // namespace ks
