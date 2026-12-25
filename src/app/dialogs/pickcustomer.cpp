#include "app/dialogs/pickcustomer.h"

#include "app/dialogs/customer.h"
#include "app/ui/dialog.h"
#include "app/ui/table.h"

#include <QCoreApplication>
#include <QKeyEvent>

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
        edit->installEventFilter(this);
        addWidget(m_search);
        auto *table = m_list->table();
        table->setObjectName(u"customer.table"_s);
        table->setAccessibleName(tr("Daftar pelanggan"));
        table->setChooser(true);
        table->setColumns({{tr("Nama")}, {tr("Sisa kasbon"), 120, Qt::AlignRight}});
        m_list->setFixedHeight(286);
        addWidget(m_list);
        m_pick = addAction(tr("Pilih"));
        m_pick->setObjectName(u"customer.pick"_s);
        m_new = addChoice(tr("Pelanggan baru"), Button::Kind::Plain);
        m_new->setObjectName(u"customer.new"_s);

        connect(edit, &QLineEdit::textChanged, this, [this] { fill(); });
        connect(table, &DataTable::picked, this, [this](qint64 id) { choose(id); });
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
            create(); // namanya belum ada di daftar
    }

    // Tombol panah menggeser pilihan di daftar tanpa meninggalkan kolom cari.
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (object == m_search->edit() && event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent *>(event)->key();
            if (key == Qt::Key_Down || key == Qt::Key_Up || key == Qt::Key_PageDown || key == Qt::Key_PageUp) {
                QCoreApplication::sendEvent(m_list->table(), event);
                return true;
            }
        }
        return Dialog::eventFilter(object, event);
    }

private:
    void fill()
    {
        const auto text = m_search->edit()->text().simplified();
        QList<TableRow> rows;
        for (const auto &c : m_context.customers().list(text))
            rows << TableRow{c.id, {{c.name, TableCell::Look::Strong}, {c.debt > 0 ? formatRupiah(c.debt) : tr("Lunas"), c.debt > 0 ? TableCell::Look::Plain : TableCell::Look::Soft}}};
        if (text.isEmpty())
            m_list->setRows(rows, tr("Belum ada pelanggan"), tr("Tambahkan pelanggan yang boleh kasbon."));
        else
            m_list->setRows(rows, tr("Pelanggan tidak ditemukan"), tr("Tekan Enter untuk menambah %1.").arg(text));
        m_list->table()->select(rows.isEmpty() ? std::nullopt : std::optional(rows.first().id));
        m_pick->setLabel(rows.isEmpty() ? tr("Pelanggan baru") : tr("Pilih")); // satu tombol saja kalau tidak ada yang bisa dipilih
        m_new->setVisible(!rows.isEmpty());
    }

    void choose(qint64 id)
    {
        chosen = m_context.customers().customer(id);
        if (chosen)
            accept();
    }

    void create()
    {
        const auto known = m_context.customers().list(m_search->edit()->text());
        // Kalau yang dicari sudah ada, tombol Pelanggan baru berarti orang lain dengan nama yang mirip.
        chosen = editCustomer(this, m_context, {0, known.isEmpty() ? m_search->edit()->text().simplified() : QString()});
        if (chosen)
            accept();
    }

    AppContext &m_context;
    SearchField *m_search;
    TablePanel *m_list;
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
