#include "app/export/exportbutton.h"

#include "app/dialogs/exportas.h"
#include "app/language.h"
#include "app/ui/toast.h"

#include <QDir>
#include <QFileDialog>
#include <QStandardPaths>

#include <windows.h>

using namespace Qt::StringLiterals;

namespace ks {

CsvStyle windowsCsvStyle()
{
    const auto setting = [](LCTYPE type, QChar fallback) {
        wchar_t text[8] = {};
        return GetLocaleInfoEx(LOCALE_NAME_USER_DEFAULT, type, text, int(std::size(text))) == 2 ? QChar(text[0]) : fallback;
    };
    CsvStyle style{setting(LOCALE_SLIST, u';'), setting(LOCALE_SDECIMAL, u',')};
    if (style.separator == style.decimal)
        style.separator = u';';
    return style;
}

ExportButton::ExportButton(Exporter &exporter, std::function<Content()> content, QWidget *parent)
    : Button({}, parent, Kind::White), m_exporter(exporter), m_content(std::move(content))
{
    m_choosePath = [this](const QString &suggested, const QString &filter) {
        const auto folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
        return QFileDialog::getSaveFileName(this, {}, QDir(folder).filePath(suggested), filter);
    };
    connect(this, &QPushButton::clicked, this, &ExportButton::ask);
    connect(&m_exporter, &Exporter::busyChanged, this, &ExportButton::retranslate);
    connect(&m_exporter, &Exporter::finished, this, [this](const QString &path, const std::optional<Error> &error) {
        if (path != std::exchange(m_path, {}))
            return;
        const QFileInfo file(path);
        toast(this, error ? errorText(*error) : tr("%1 tersimpan di folder %2.").arg(file.fileName(), file.dir().dirName()));
    });
}

void ExportButton::retranslate()
{
    setEnabled(!m_exporter.busy());
    setLabel(m_exporter.busy() ? tr("Menyimpan…") : tr("Ekspor"));
}

void ExportButton::ask()
{
    const auto content = m_content();
    QStringList names;
    for (const auto &table : content.tables)
        names << table.name;
    const auto choice = askExport(this, tr("Ekspor %1").arg(content.title), names, m_google != nullptr);
    if (!choice)
        return;
    if (choice->google)
        return m_google(content);
    ExportJob job{{}, choice->format, content.title, content.tables, m_csv ? *m_csv : windowsCsvStyle(), uiLanguage()};
    auto name = content.name;
    if (job.format == FileFormat::Csv) {
        job.tables = {content.tables.value(choice->table)};
        name = job.tables.first().name;
    }
    const QString endings[] = {u"pdf"_s, u"xlsx"_s, u"csv"_s, u"ods"_s, u"html"_s};
    const auto ending = endings[int(job.format)];
    job.path = m_choosePath(name + u' ' + content.dates + u'.' + ending, ending.toUpper() + u" (*."_s + ending + u')');
    if (job.path.isEmpty())
        return;
    m_path = job.path;
    m_exporter.start(job);
}

} // namespace ks
