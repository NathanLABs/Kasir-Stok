#include "core/zipfile.h"

#include <miniz.h>

namespace ks {

namespace {

Error failed(mz_zip_archive &archive)
{
    const Error error{ErrorCode::FileNotSaved, {}, QString::fromLatin1(mz_zip_get_error_string(mz_zip_get_last_error(&archive)))};
    mz_zip_writer_end(&archive);
    return error;
}

} // namespace

Result<QByteArray> writeZip(const QList<ZipEntry> &entries)
{
    mz_zip_archive archive{};
    if (!mz_zip_writer_init_heap(&archive, 0, 64 * 1024))
        return failed(archive);
    for (const auto &entry : entries) {
        const auto level = entry.stored ? MZ_NO_COMPRESSION : MZ_BEST_SPEED;
        if (!mz_zip_writer_add_mem(&archive, entry.name.toUtf8().constData(), entry.data.constData(), size_t(entry.data.size()), mz_uint(level)))
            return failed(archive);
    }
    void *data = nullptr;
    size_t size = 0;
    if (!mz_zip_writer_finalize_heap_archive(&archive, &data, &size))
        return failed(archive);
    const QByteArray zip(static_cast<const char *>(data), qsizetype(size));
    mz_free(data);
    mz_zip_writer_end(&archive);
    return zip;
}

struct ZipReader::Archive
{
    mz_zip_archive zip{};
};

ZipReader::ZipReader(QByteArray zip) : m_zip(std::move(zip)), m_archive(std::make_unique<Archive>())
{
    m_ok = !m_zip.isEmpty() && mz_zip_reader_init_mem(&m_archive->zip, m_zip.constData(), size_t(m_zip.size()), 0);
}

ZipReader::~ZipReader()
{
    if (m_ok)
        mz_zip_reader_end(&m_archive->zip);
}

std::optional<QByteArray> ZipReader::read(const QString &name, qint64 limit) const
{
    if (!m_ok)
        return {};
    auto *zip = &m_archive->zip;
    mz_uint32 index = 0;
    mz_zip_archive_file_stat about{};
    if (!mz_zip_reader_locate_file_v2(zip, name.toUtf8().constData(), nullptr, 0, &index) || !mz_zip_reader_file_stat(zip, index, &about))
        return {};
    if (about.m_uncomp_size > mz_uint64(limit))
        return {};
    QByteArray data(qsizetype(about.m_uncomp_size), Qt::Uninitialized);
    if (!mz_zip_reader_extract_to_mem(zip, index, data.data(), size_t(data.size()), 0))
        return {};
    return data;
}

} // namespace ks
