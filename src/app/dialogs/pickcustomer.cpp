#include "app/dialogs/pickcustomer.h"

#include "app/dialogs/customer.h"
#include "app/ui/dialog.h"
#include "app/ui/table.h"

#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class PickDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(PickDialog)
public:
    PickDialog(QWidget *parent, AppContext &context)
        : Dialog(parent, tr("Pilih pelanggan")), m_context(context), m_search(new SearchField(SearchField::Look::Small)), m_list(new TablePanel)
    {
        auto *edit = m_search->edit();
        edit->setObjectName(u"customer.search"_s);
        edit->setPlaceholderText(tr("Cari nama atau nomor telepon"));
        edit->setAccessibleName(tr("Cari nama atau nomor telepon"));
        addWidget(m_search);
        auto *table = m_list->table();
        table->setObjectName(u"customer.table"_s);
        table->setAccessibleName(tr("Daftar pelanggan"));
        table->setChooser(true);
        table->setColumns({{tr("Nama")}, {tr("Sisa kasbon"), 120, Qt::AlignRight}});
        m_list->setFixedHeight(286);
        steerWithArrows(edit, table);
        addWidget(m_list);
        m_pick = addAction(tr("Pilih"));
        m_pick->setObjectName(u"customer.pick"_s);
        m_new = addChoice(tr("Pelanggan baru"), Button::Kind::Plain);
        m_new->setObjectName(u"customer.new"_s);

        connect(edit, &QLineEdit::textChanged, this, [this] { fill(); });
        connect(table, &DataTable::picked, this, [this](qint64 id) { choose(id); });
        connect(table->selectionModel(), &QItemSelectionModel::currentRowChanged, this, [this] {
            if (!m_filling)
                m_choice.remember(m_search->edit()->text().simplified(), m_list->table()->selected());
            sync();
        });
        connect(m_new, &QPushButton::clicked, this, [this] { create(); });
        fill();
        edit->setFocus();
    }

    std::optional<Customer> chosen;

protected:
    void submit() override
    {
        if (const auto id = m_list->table()->selected())
            choose(*id);
        else
            create();
    }

private:
    void fill()
    {
        m_filling = true;
        const auto text = m_search->edit()->text().simplified();
        const auto found = m_context.customers().list(text);
        QList<TableRow> rows;
        for (const auto &c : found)
            rows << TableRow{c.id, {{c.name, TableCell::Look::Strong}, {c.debt > 0 ? formatRupiah(c.debt) : tr("Lunas", "kasbon"), c.debt > 0 ? TableCell::Look::Plain : TableCell::Look::Soft}}};
        if (text.isEmpty())
            m_list->setRows(rows, tr("Belum ada pelanggan"), tr("Tambahkan pelanggan yang boleh kasbon."));
        else
            m_list->setRows(rows, tr("Pelanggan tidak ditemukan"), tr("Tekan Enter untuk menambah %1.").arg(text));
        // Enter tidak boleh memilih orang yang namanya hanya mirip
        const bool sure = !text.isEmpty() && !found.isEmpty() && isCloseMatch(found.first(), text);
        if (!m_choice.restore(m_list->table(), text))
            m_list->table()->select(sure ? std::optional(found.first().id) : std::nullopt);
        m_filling = false;
        sync();
    }

    void sync()
    {
        const bool picked = m_list->table()->selected().has_value();
        const bool fresh = !picked && (m_list->table()->rowCount() == 0 || !m_search->edit()->text().simplified().isEmpty());
        m_pick->setLabel(fresh ? tr("Pelanggan baru") : tr("Pilih"));
        m_pick->setEnabled(picked || fresh);
        m_new->setVisible(!fresh);
    }

    void choose(qint64 id)
    {
        chosen = m_context.customers().customer(id);
        if (chosen)
            accept();
    }

    void create()
    {
        const auto *table = m_list->table();
        const auto name = table->selected() ? QString() : m_search->edit()->text().simplified();
        QStringList similar;
        for (int row = 0; !name.isEmpty() && row < table->rowCount(); ++row)
            similar << table->textAt(row, 0);
        chosen = editCustomer(this, m_context, {0, name}, similar);
        if (chosen)
            accept();
    }

    AppContext &m_context;
    SearchField *m_search;
    TablePanel *m_list;
    Choice m_choice;
    bool m_filling = false;
    Button *m_pick = nullptr;
    Button *m_new = nullptr;
};

} // namespace

std::optional<Customer> pickCustomer(QWidget *parent, AppContext &context)
{
    PickDialog dialog(parent, context);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.chosen;
}

} // namespace ks
