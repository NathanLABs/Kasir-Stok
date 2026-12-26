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
constexpr int kMostTitles = 6;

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
        m_notice = makeLabel({}, "strong");
        m_notice->setObjectName(u"import.notice"_s);
        m_notice->setWordWrap(true);
        addWidget(m_notice);

        m_result = new QWidget;
        auto *result = new QVBoxLayout(m_result);
        result->setContentsMargins(0, 0, 0, 0);
        result->setSpacing(8);
        m_summary->setObjectName(u"import.summary"_s);
        m_table->setObjectName(u"import.table"_s);
        m_table->setAccessibleName(tr("Isi file"));
        m_table->setColumns({{tr("Baris"), 70, Qt::AlignRight}, {tr("Nama"), 210}, {tr("Keterangan"), 0, Qt::AlignLeft, 0, true}});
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
        connect(m_existing, &Segmented::changed, this, [this] { list(); });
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
        m_sheet = {};
        const auto plan = read(path);
        setError(plan.ok() ? QString() : errorText(plan.error()));
        show(plan.ok() ? plan.value() : ImportPlan());
        if (m_save->isEnabled())
            m_save->setFocus();
    }

    Result<ImportPlan> read(const QString &path)
    {
        QFile file(path);
        if (file.size() > kLargest)
            return ErrorCode::ImportTooLarge;
        if (!file.open(QIODevice::ReadOnly))
            return {ErrorCode::FileBusy, {QFileInfo(path).fileName()}};
        const auto rows = readSheet(file.readAll(), path, &m_sheet);
        return rows.ok() ? m_context.importer().plan(rows.value()) : rows.error();
    }

    void show(const ImportPlan &plan)
    {
        m_plan = plan;
        QStringList notes;
        if (plan.shrunk)
            notes << tr("Banyak harga di file ini kehilangan ribuannya, misalnya 15.000 jadi 15. Betulkan juga kolom modal, kemasan, dan stoknya.");
        if (m_sheet.others > 0)
            notes << tr("Yang dibaca lembar %1. %n lembar lain tidak ikut.", nullptr, m_sheet.others).arg(m_sheet.name);
        if (const int more = int(plan.unused.size()) - kMostTitles; !plan.unused.isEmpty())
            notes << tr("Kolom yang tidak dipakai: %1.").arg(plan.unused.first(qMin(plan.unused.size(), kMostTitles)).join(u", "_s) + (more > 0 ? tr(", dan %n lagi", nullptr, more) : QString()));
        m_notice->setText(notes.join(u' '));
        m_notice->setVisible(!notes.isEmpty());
        const int least = notes.isEmpty() ? 230 : 184;
        m_table->setFixedHeight(qBound(least, parentWidget()->window()->height() - 640 + least, 460));

        const int ready = plan.count(Status::New), existing = plan.count(Status::Existing), wrong = plan.count(Status::Problem);
        m_result->setVisible(!plan.rows.isEmpty());
        m_choose->setKind(plan.rows.isEmpty() ? Button::Kind::Main : Button::Kind::Plain);
        m_existingField->setVisible(existing > 0);
        {
            const QSignalBlocker quiet(m_existing);
            m_existing->setCurrent(0);
        }
        list();
        if (ready + existing == 0 && wrong > 0)
            setError(tr("Betulkan dulu filenya sesuai keterangan di atas, lalu pilih lagi."));
    }

    bool updating() const { return m_existing->current() == 1; }

    // sel rumus atau koma yang salah baca paling gampang ketahuan dari sini
    bool atLoss(const ImportRow &row) const
    {
        const auto price = row.draft.units.value(0).price;
        return row.status == Status::New ? price < row.unitCost : row.status == Status::Existing && updating() && price < row.currentCost;
    }

    // permen Rp500 wajar, tapi bisa juga 340.000 yang kehilangan ribuannya
    static bool isCheap(const ImportRow &row)
    {
        const auto &base = row.draft.units.value(0);
        return row.status == Status::New && base.price < 1000 && base.name != u"gram"_s && base.name != u"ml"_s;
    }

    bool isChanging(const ImportRow &row) const { return row.status == Status::Existing && updating() && !row.changes().isEmpty(); }

    QString describe(const ImportRow &row) const
    {
        const auto money = [](Rupiah amount) { return formatRupiah(amount, true); };
        const auto &units = row.draft.units;
        QStringList parts;
        if (row.status == Status::Existing) {
            if (!updating())
                return tr("Sudah ada");
            for (const auto &[unit, price] : row.changes())
                parts << (unit.isBase ? QString() : unit.name + u' ') + tr("%1 jadi %2").arg(money(unit.price), money(price));
            if (parts.isEmpty())
                parts << tr("harganya tetap");
            if (atLoss(row))
                parts << tr("di bawah modal %1").arg(money(row.currentCost));
            return tr("Sudah ada: %1").arg(parts.join(u", "_s));
        }
        parts << tr("%1 per %2").arg(money(units[0].price), units[0].name);
        if (row.draft.kind != SellKind::Count)
            parts << (row.draft.kind == SellKind::Weight ? tr("ditimbang") : tr("ditakar"));
        if (row.unitCost > 0)
            parts << (atLoss(row) ? tr("di bawah modal %1") : tr("modal %1")).arg(money(row.unitCost));
        if (row.stock > 0)
            parts << tr("stok %1").arg(formatQty(row.stock));
        for (const auto &unit : units.sliced(1))
            parts << QStringList{unit.name, formatQty(unit.factor), units[0].name, money(unit.price)}.join(u' ');
        return tr("Siap: %1").arg(parts.join(u", "_s));
    }

    void list()
    {
        const int ready = m_plan.count(Status::New), existing = m_plan.count(Status::Existing), wrong = m_plan.count(Status::Problem);
        const auto losses = std::count_if(m_plan.rows.begin(), m_plan.rows.end(), [this](const ImportRow &row) { return atLoss(row); });
        const auto cheap = std::count_if(m_plan.rows.begin(), m_plan.rows.end(), isCheap);
        m_changing = int(std::count_if(m_plan.rows.begin(), m_plan.rows.end(), [this](const ImportRow &row) { return isChanging(row); }));
        QStringList parts;
        if (ready > 0)
            parts << tr("%n siap", nullptr, ready);
        if (existing > 0)
            parts << tr("%n sudah ada", nullptr, existing);
        if (existing > 0 && updating())
            parts << (m_changing > 0 ? tr("%n harga berubah", nullptr, m_changing) : tr("harganya sama semua"));
        if (wrong > 0)
            parts << tr("%n bermasalah", nullptr, wrong);
        if (losses > 0)
            parts << tr("%n di bawah modal", nullptr, int(losses));
        if (cheap > 0)
            parts << tr("%n di bawah Rp1.000", nullptr, int(cheap));
        m_summary->setText(parts.join(u", "_s));

        // yang perlu dilihat duluan, yang tidak berubah belakangan
        const auto rank = [this](const ImportRow &row) {
            return row.status == Status::Problem ? 0 : atLoss(row) ? 1 : isCheap(row) ? 2 : isChanging(row) ? 3 : row.status == Status::New ? 4 : 5;
        };
        QList<TableRow> rows;
        for (int turn = 0; turn < 6; ++turn) {
            for (const auto &row : m_plan.rows) {
                if (rank(row) != turn)
                    continue;
                rows << TableRow{row.line,
                                 {{QString::number(row.line), TableCell::Look::Soft},
                                  {row.draft.name, TableCell::Look::Strong},
                                  {turn == 0 ? rowProblemText(*row.problem, row.args) : describe(row), turn < 4 ? TableCell::Look::Plain : TableCell::Look::Soft}}};
            }
        }
        m_table->setRows(rows);
        sync();
    }

    void sync()
    {
        const int added = m_plan.count(Status::New), updated = m_changing;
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
    int m_changing = 0;
    SheetInfo m_sheet;
    Button *m_choose;
    QLabel *m_file;
    QLabel *m_notice;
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
