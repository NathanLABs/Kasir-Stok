#pragma once

#include "core/result.h"

#include <QByteArray>
#include <QList>

#include <memory>
#include <optional>

namespace ks {

struct ZipEntry
{
    QString name;
    QByteArray data;
    bool stored = false;
};

Result<QByteArray> writeZip(const QList<ZipEntry> &entries);

class ZipReader
{
public:
    explicit ZipReader(QByteArray zip);
    ~ZipReader();

    bool ok() const { return m_ok; }
    std::optional<QByteArray> read(const QString &name, qint64 limit = 64 * 1024 * 1024) const;

private:
    struct Archive;
    const QByteArray m_zip;
    std::unique_ptr<Archive> m_archive;
    bool m_ok = false;
};

} // namespace ks
