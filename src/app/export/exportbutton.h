#pragma once

#include "app/export/exporter.h"
#include "app/ui/controls.h"

namespace ks {

CsvStyle windowsCsvStyle();

class ExportButton : public Button
{
    Q_OBJECT
public:
    struct Content
    {
        QString title;
        QString name;  // "Laporan"
        QString dates; // "2026-12-23"
        QList<SheetTable> tables;
    };

    ExportButton(Exporter &exporter, std::function<Content()> content, QWidget *parent = nullptr);

    void setPathChooser(std::function<QString(const QString &suggested, const QString &filter)> choose) { m_choosePath = std::move(choose); }
    void setGoogle(std::function<void(const Content &)> send) { m_google = std::move(send); }
    void setCsvStyle(const CsvStyle &style) { m_csv = style; }
    void retranslate();

private:
    void ask();

    Exporter &m_exporter;
    std::function<Content()> m_content;
    std::function<QString(const QString &, const QString &)> m_choosePath;
    std::function<void(const Content &)> m_google;
    std::optional<CsvStyle> m_csv;
    QString m_path;
};

} // namespace ks
