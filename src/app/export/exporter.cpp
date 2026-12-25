#include "app/export/exporter.h"

#include "app/export/tablepages.h"

#include <QDir>
#include <QFileInfo>
#include <QSaveFile>

#include <windows.h>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

bool heldByOther(const QString &path)
{
    const auto native = QDir::toNativeSeparators(path);
    const auto file = CreateFileW(reinterpret_cast<const wchar_t *>(native.utf16()), GENERIC_WRITE | DELETE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE,
                                  nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE)
        return GetLastError() == ERROR_SHARING_VIOLATION;
    CloseHandle(file);
    return false;
}

Result<QByteArray> contentOf(const ExportJob &job)
{
    switch (job.format) {
    case FileFormat::Pdf: return toPdf(job.title, job.tables, job.language);
    case FileFormat::Xlsx: return toXlsx(job.tables);
    case FileFormat::Csv: return toCsv(job.tables.value(0), job.csv);
    case FileFormat::Ods: return toOds(job.tables);
    case FileFormat::Html: return toHtml(job.title, job.tables, job.language);
    }
    return ErrorCode::FileNotSaved;
}

} // namespace

std::optional<Error> writeExport(const ExportJob &job)
{
    const auto name = QFileInfo(job.path).fileName();
    if (heldByOther(job.path))
        return Error{ErrorCode::FileBusy, {name}};
    const auto content = contentOf(job);
    if (!content.ok())
        return Error{ErrorCode::FileNotSaved, {name}, content.error().detail};
    QSaveFile file(job.path);
    if (file.open(QIODevice::WriteOnly) && file.write(content.value()) == content.value().size() && file.commit())
        return {};
    return Error{heldByOther(job.path) ? ErrorCode::FileBusy : ErrorCode::FileNotSaved, {name}, file.errorString()};
}

Exporter::Exporter()
{
    m_worker.moveToThread(&m_thread);
    m_thread.setObjectName(u"ekspor"_s);
    m_thread.start();
}

Exporter::~Exporter()
{
    QMetaObject::invokeMethod(&m_worker, [this] { m_thread.quit(); });
    m_thread.wait();
}

void Exporter::start(const ExportJob &job)
{
    ++m_running;
    emit busyChanged();
    QMetaObject::invokeMethod(&m_worker, [this, job, writer = m_writer] {
        const auto error = writer(job);
        QMetaObject::invokeMethod(this, [this, path = job.path, error] {
            if (error)
                qWarning("Ekspor gagal: %s", qPrintable(error->detail));
            --m_running;
            emit busyChanged();
            emit finished(path, error);
        });
    });
}

} // namespace ks
