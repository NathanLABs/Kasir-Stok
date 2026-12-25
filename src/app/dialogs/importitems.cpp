#include "app/dialogs/importitems.h"

#include "app/images.h"
#include "app/ui/dialog.h"
#include "app/ui/table.h"
#include "app/ui/theme.h"

#include <QCoreApplication>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QHBoxLayout>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

using Status = ImportRow::Status;
constexpr qint64 kLargest = 50 * 1024 * 1024;

class ImportDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(ImportDialog)
public:
    ImportDialog(QWidget *parent, AppContext &context, const ImportHooks &hooks)
        : Dialog(parent, tr("Impor barang")), m_context(context), m_hooks(hooks), m_choose(new Button(tr("Pilih file"), nullptr, Button::Kind::Main)), m_file(makeLabel({}, "soft")), m_summary(makeLabel({}, "strong")),
          m_table(new DataTable), m_existing(new Segmented)
    {
        setContentWidth(860);
        addText(tr("Pakai file Excel (.xlsx) atau CSV dengan susunan seperti file contoh. Barang yang bermasalah tidak ikut disimpan."));
        m_choose->setObjectName(u"import.file"_s);
        auto *examples = new Button(tr("Buka folder contoh"), nullptr, Button::Kind::Plain);
        examples->setObjectName(u"import.examples"_s);
        auto *tools = new QHBoxLayout;
        tools->setSpacing(10);
        tools->addWidget(m_choose);
        tools->addWidget(examples);
        tools->addWidget(m_file, 1);
        addLayout(tools);

        m_result = new QWidget;
        auto *result = new QVBoxLayout(m_result);
        result->setContentsMargins(0, 0, 0, 0);
        result->setSpacing(8);
        m_summary->setObjectName(u"import.summary"_s);
        m_table->setObjectName(u"import.table"_s);
        m_table->setAccessibleName(tr("Isi file"));
        m_table->setColumns({{tr("Baris"), 70, Qt::AlignRight}, {tr("Nama"), 210}, {tr("Keterangan")}});
        m_table->setFixedHeight(230);
        m_existing->setObjectName(u"import.existing"_s);
        m_existing->setAccessibleName(tr("Barang yang sudah ada"));
        m_existing->setOptions({tr("Lewati"), tr("Perbarui harga jualnya")});
        m_existingField = new Field(tr("Barang yang sudah ada"), m_existing);
        result->addWidget(m_summary);
        result->addWidget(m_table);
        result->addWidget(m_existingField);
        addWidget(m_result);
        m_save = addAction(tr("Simpan"));
        m_save->setObjectName(u"import.save"_s);

        connect(m_choose, &QPushButton::clicked, this, [this] { choose(); });
        connect(examples, &QPushButton::clicked, this, [this] { m_hooks.openFolder(preparationDir()); });
        connect(m_existing, &Segmented::changed, this, [this] { sync(); });
        show({});
        m_choose->setFocus();
    }

    std::optional<ImportResult> saved;

protected:
    void submit() override
    {
        setError({});
        m_save->setLabel(tr("Menyimpan…"));
        m_save->setEnabled(false);
        m_save->repaint(); // tulisannya kelihatan dulu, baru kerja
        const auto existing = m_existing->current() == 1 ? ExistingItems::UpdatePrice : ExistingItems::Skip;
        const auto copy = m_context.backup().backupBeforeImport();
        const auto done = copy.ok() ? m_context.importer().save(m_plan, existing, m_context.actor()) : copy.error();
        if (done.ok()) {
            saved = done.value();
            return accept();
        }
        setError(errorText(done.error()));
        sync();
    }

private:
    void choose()
    {
        const auto path = m_hooks.chooseFile();
        if (path.isEmpty())
            return;
        m_file->setText(QFileInfo(path).fileName());
        const auto plan = read(path);
        setError(plan.ok() ? QString() : errorText(plan.error()));
        show(plan.ok() ? plan.value() : ImportPlan());
        if (m_save->isEnabled())
            m_save->setFocus();
    }

    Result<ImportPlan> read(const QString &path) const
    {
        QFile file(path);
        if (file.size() > kLargest)
            return ErrorCode::ImportTooLarge;
        if (!file.open(QIODevice::ReadOnly))
            return {ErrorCode::FileBusy, {QFileInfo(path).fileName()}};
        const auto rows = readSheet(file.readAll(), path);
        return rows.ok() ? m_context.importer().plan(rows.value()) : rows.error();
    }

    void show(const ImportPlan &plan)
    {
        m_plan = plan;
        const int ready = plan.count(Status::New), existing = plan.count(Status::Existing), wrong = plan.count(Status::Problem);
        QStringList parts;
        if (ready > 0)
            parts << tr("%n siap", nullptr, ready);
        if (existing > 0)
            parts << tr("%n sudah ada", nullptr, existing);
        if (wrong > 0)
            parts << tr("%n bermasalah", nullptr, wrong);
        m_summary->setText(parts.join(u", "_s));

        QList<TableRow> rows;
        for (const auto status : {Status::Problem, Status::Existing, Status::New}) {
            for (const auto &row : plan.rows) {
                if (row.status != status)
                    continue;
                const auto what = status == Status::Problem ? rowProblemText(*row.problem, row.args) : status == Status::Existing ? tr("Sudah ada") : tr("Siap");
                rows << TableRow{row.line,
                                 {{QString::number(row.line), TableCell::Look::Soft},
                                  {row.draft.name, TableCell::Look::Strong},
                                  {what, status == Status::Problem ? TableCell::Look::Plain : TableCell::Look::Soft}}};
            }
        }
        m_table->setRows(rows);
        m_result->setVisible(!rows.isEmpty());
        m_choose->setKind(rows.isEmpty() ? Button::Kind::Main : Button::Kind::Plain);
        m_existingField->setVisible(existing > 0);
        m_existing->setCurrent(0);
        sync();
        if (ready + existing == 0 && wrong > 0)
            setError(tr("Betulkan dulu filenya sesuai keterangan di atas, lalu pilih lagi."));
    }

    void sync()
    {
        const int added = m_plan.count(Status::New), updated = m_existing->current() == 1 ? m_plan.count(Status::Existing) : 0;
        const auto items = tr("Simpan %n barang", nullptr, added);
        m_save->setLabel(added == 0 && updated == 0 ? tr("Simpan")
                         : updated == 0             ? items
                         : added == 0               ? tr("Perbarui %n harga", nullptr, updated)
                                                    : items + u", "_s + tr("perbarui %n harga", nullptr, updated));
        m_save->setEnabled(added + updated > 0);
    }

    AppContext &m_context;
    const ImportHooks m_hooks;
    ImportPlan m_plan;
    Button *m_choose;
    QLabel *m_file;
    QWidget *m_result;
    QLabel *m_summary;
    DataTable *m_table;
    Segmented *m_existing;
    Field *m_existingField;
    Button *m_save;
};

} // namespace

std::optional<ImportResult> importItemsDialog(QWidget *parent, AppContext &context, const ImportHooks &hooks)
{
    ImportDialog dialog(parent, context, hooks);
    dialog.exec();
    return dialog.saved;
}

} // namespace ks
