#pragma once

#include "core/exportfile.h"

#include <QObject>
#include <QThread>

#include <functional>

namespace ks {

enum class FileFormat { Pdf, Xlsx, Csv, Ods, Html };

struct ExportJob
{
    QString path;
    FileFormat format = FileFormat::Pdf;
    QString title;
    QList<SheetTable> tables;
    CsvStyle csv;
    QString language;
};

std::optional<Error> writeExport(const ExportJob &job);

// menulis file di belakang layar
class Exporter : public QObject
{
    Q_OBJECT
public:
    using Writer = std::function<std::optional<Error>(const ExportJob &)>;

    Exporter();
    ~Exporter() override;

    void setWriter(Writer writer) { m_writer = std::move(writer); }
    void start(const ExportJob &job);
    bool busy() const { return m_running > 0; }

signals:
    void busyChanged();
    void finished(const QString &path, const std::optional<ks::Error> &error);

private:
    Writer m_writer = writeExport;
    QThread m_thread;
    QObject m_worker;
    int m_running = 0;
};

} // namespace ks
