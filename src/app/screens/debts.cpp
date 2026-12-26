#include "app/screens/debts.h"

#include "app/dialogs/correctdebt.h"
#include "app/dialogs/customer.h"
#include "app/dialogs/installment.h"
#include "app/language.h"
#include "app/reasons.h"
#include "app/ui/controls.h"
#include "app/ui/emptystate.h"
#include "app/ui/table.h"
#include "app/ui/toast.h"

#include <QHBoxLayout>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {
constexpr int kEntries = 200;
}

DebtsScreen::DebtsScreen(AppContext &context, QWidget *parent)
    : Screen(parent), m_context(context), m_title(makeLabel({}, "title", this)), m_new(new Button({}, this, Button::Kind::Main)),
      m_search(new SearchField(SearchField::Look::Small, {}, this)), m_list(new TablePanel(this)), m_summary(makeLabel({}, "strong", this))
{
    m_new->setObjectName(u"debts.new"_s);
    m_search->edit()->setObjectName(u"debts.search"_s);
    m_list->table()->setObjectName(u"debts.table"_s);
    steerWithArrows(m_search->edit(), m_list->table());

    auto *head = new QHBoxLayout;
    head->addWidget(m_title);
    head->addStretch();
    head->addWidget(m_new);
    auto *left = new QVBoxLayout;
    left->setContentsMargins(20, 18, 20, 18);
    left->setSpacing(14);
    left->addLayout(head);
    left->addWidget(m_search);
    left->addWidget(m_list, 1);
    left->addWidget(m_summary);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(left, 1);
    layout->addWidget(buildSheet());

    connect(m_new, &QPushButton::clicked, this, &DebtsScreen::addCustomer);
    connect(m_search->edit(), &QLineEdit::textChanged, this, [this] {
        m_list->table()->select({});
        fill();
    });
    connect(m_list->table(), &DataTable::picked, this, [this](qint64 id) {
        m_choice.remember(m_search->edit()->text().simplified(), id);
        show(id);
    });
    connect(m_list->empty(), &EmptyState::actionClicked, this, &DebtsScreen::addCustomer);
    DebtsScreen::retranslate();
}

QWidget *DebtsScreen::buildSheet()
{
    auto *sheet = makePanel("sheet", this);
    sheet->setFixedWidth(440);
    m_nothing = new EmptyState;

    auto *details = new QWidget;
    m_name = makeLabel({}, "title");
    m_name->setWordWrap(true);
    m_name->setMinimumWidth(1);
    m_phone = makeLabel({}, "soft");
    m_edit = new Button;
    m_edit->setObjectName(u"debts.edit"_s);
    auto *names = new QVBoxLayout;
    names->setSpacing(0);
    names->addWidget(m_name);
    names->addWidget(m_phone);
    auto *head = new QHBoxLayout;
    head->setSpacing(12);
    head->addLayout(names, 1);
    head->addWidget(m_edit, 0, Qt::AlignTop);

    auto *owed = makePanel("quiet");
    m_balanceLabel = makeLabel({}, "strong");
    m_balance = new FitLabel(40, 800);
    m_balance->setObjectName(u"debts.balance"_s);
    m_balance->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto *sum = new QHBoxLayout(owed);
    sum->setContentsMargins(18, 10, 18, 10);
    sum->addWidget(m_balanceLabel);
    sum->addWidget(m_balance, 1);

    m_entriesTitle = makeLabel({}, "strong");
    m_entries = makeScroll();
    m_pay = new Button({}, nullptr, Button::Kind::Main);
    m_pay->setObjectName(u"debts.pay"_s);
    m_correct = new Button;
    m_correct->setObjectName(u"debts.correct"_s);
    auto *actions = new QHBoxLayout;
    actions->setSpacing(10);
    for (auto *button : {m_pay, m_correct}) {
        button->setFixedHeight(50);
        actions->addWidget(button, button == m_pay ? 1 : 0);
    }
    m_pay->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);

    auto *layout = new QVBoxLayout(details);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    layout->addLayout(head);
    layout->addWidget(owed);
    layout->addWidget(m_entriesTitle);
    layout->addWidget(m_entries, 1);
    layout->addLayout(actions);

    m_pages = new QStackedWidget;
    m_pages->addWidget(m_nothing);
    m_pages->addWidget(details);
    auto *outer = new QVBoxLayout(sheet);
    outer->setContentsMargins(22, 18, 22, 20);
    outer->addWidget(m_pages);

    connect(m_edit, &QPushButton::clicked, this, &DebtsScreen::editChosen);
    connect(m_pay, &QPushButton::clicked, this, &DebtsScreen::receive);
    connect(m_correct, &QPushButton::clicked, this, &DebtsScreen::correct);
    return sheet;
}

void DebtsScreen::refresh()
{
    {
        const QSignalBlocker quiet(m_search->edit());
        m_search->edit()->clear();
    }
    m_list->table()->select({});
    m_choice = {};
    m_correct->setLocked(!m_context.isOwner());
    fill();
    m_search->edit()->setFocus();
}

void DebtsScreen::retranslate()
{
    Screen::retranslate();
    m_title->setText(tr("Kasbon"));
    m_new->setLabel(tr("Pelanggan baru"));
    m_search->edit()->setPlaceholderText(tr("Cari nama atau nomor telepon"));
    m_search->edit()->setAccessibleName(tr("Cari nama atau nomor telepon"));
    m_list->table()->setAccessibleName(tr("Daftar pelanggan"));
    m_list->table()->setColumns({{tr("Nama")}, {tr("Sisa"), 130, Qt::AlignRight}, {tr("Terakhir"), 130}});
    m_nothing->setContent(tr("Pilih pelanggan"), tr("Riwayat kasbon dan cicilannya tampil di sini."));
    m_edit->setLabel(tr("Ubah"));
    m_balanceLabel->setText(tr("Sisa kasbon"));
    m_entriesTitle->setText(tr("Riwayat"));
    m_pay->setLabel(tr("Terima cicilan"));
    m_correct->setLabel(tr("Koreksi kasbon"));
    if (m_context.user)
        fill();
}

void DebtsScreen::fill()
{
    const auto text = m_search->edit()->text().simplified();
    const auto today = m_context.clock().now().date();
    QList<TableRow> rows;
    for (const auto &c : m_context.customers().list(text))
        rows << TableRow{c.id,
                         {{c.name, TableCell::Look::Strong},
                          {c.debt > 0 ? formatRupiah(c.debt) : tr("Lunas", "kasbon"), c.debt > 0 ? TableCell::Look::Strong : TableCell::Look::Soft},
                          {c.lastAt ? uiDaysAgo(c.lastAt->date(), today) : u"-"_s}}};
    if (text.isEmpty())
        m_list->setRows(rows, tr("Belum ada pelanggan"), tr("Tambahkan pelanggan yang boleh kasbon."), tr("Pelanggan baru"));
    else
        m_list->setRows(rows, tr("Pelanggan tidak ditemukan"), tr("Coba nama lain, atau tambah pelanggan baru."));

    int owing = 0;
    Rupiah total = 0;
    for (const auto &c : m_context.customers().list()) {
        owing += c.debt > 0;
        total += c.debt;
    }
    m_summary->setText(owing > 0 ? tr("%n pelanggan punya kasbon, jumlahnya %1", nullptr, owing).arg(formatRupiah(total, true))
                                 : tr("Tidak ada kasbon yang belum dibayar."));

    auto *table = m_list->table();
    if (!m_choice.restore(table, text) && !table->selected() && !rows.isEmpty())
        table->select(rows.first().id);
    show(table->selected());
}

void DebtsScreen::open(qint64 id)
{
    const auto found = m_context.customers().list(m_search->edit()->text());
    if (std::none_of(found.begin(), found.end(), [id](const Customer &c) { return c.id == id; })) {
        const QSignalBlocker quiet(m_search->edit());
        m_search->edit()->clear();
    }
    m_choice.remember(m_search->edit()->text().simplified(), id);
    fill();
}

void DebtsScreen::show(std::optional<qint64> id)
{
    m_customer = id ? m_context.customers().customer(*id) : std::nullopt;
    m_pages->setCurrentIndex(m_customer ? 1 : 0);
    if (!m_customer)
        return;
    m_name->setText(m_customer->name);
    m_phone->setText(m_customer->phone);
    m_phone->setVisible(!m_customer->phone.isEmpty());
    const bool owing = m_customer->debt > 0;
    m_balance->setText(owing ? formatRupiah(m_customer->debt, true) : tr("Lunas", "kasbon"));
    m_pay->setEnabled(owing);
    showEntries();
}

void DebtsScreen::showEntries()
{
    auto *list = new QWidget;
    list->setObjectName(u"debts.entries"_s);
    auto *rows = new QVBoxLayout(list);
    rows->setContentsMargins(0, 0, 6, 0);
    rows->setSpacing(0);
    const auto today = m_context.clock().now().date();
    const auto entries = m_context.customers().entries(m_customer->id, kEntries);
    for (const auto &entry : entries) {
        auto *row = new QWidget(list);
        auto *layout = new QVBoxLayout(row);
        layout->setContentsMargins(0, 8, 0, 8);
        layout->setSpacing(0);
        auto *what = makeLabel(debtText(entry), "strong");
        what->setWordWrap(true);
        what->setMinimumWidth(1);
        auto *amount = makeLabel((entry.amount > 0 ? u"+"_s : QString()) + formatRupiah(entry.amount), "strong");
        auto *top = new QHBoxLayout;
        top->setSpacing(12);
        top->addWidget(what, 1);
        top->addWidget(amount, 0, Qt::AlignTop);
        layout->addLayout(top);
        const auto who = entry.approvedByName.isEmpty() || entry.approvedByName == entry.userName
            ? entry.userName
            : tr("%1, izin %2").arg(entry.userName, entry.approvedByName);
        auto *when = makeLabel(uiDayMonth(entry.at.date(), today) + u' ' + uiTime(entry.at) + u", "_s + who, "note");
        when->setWordWrap(true);
        layout->addWidget(when);
        if (!entry.note.isEmpty()) {
            auto *note = makeLabel(entry.note, "note");
            note->setWordWrap(true);
            layout->addWidget(note);
        }
        rows->addWidget(row);
    }
    if (entries.isEmpty())
        rows->addWidget(makeLabel(tr("Belum ada kasbon."), "soft"));
    else if (entries.size() == kEntries)
        rows->addWidget(makeLabel(tr("Hanya %n catatan terakhir yang tampil.", nullptr, kEntries), "note"));
    rows->addStretch();
    setScrollContent(m_entries, list);
}

void DebtsScreen::addCustomer()
{
    const auto text = m_search->edit()->text().simplified();
    const auto similar = m_context.customers().list(text);
    const auto added = editCustomer(this, m_context, {0, similar.isEmpty() || !isCloseMatch(similar.first(), text) ? text : QString()});
    if (added)
        open(added->id);
}

void DebtsScreen::editChosen()
{
    if (m_customer && editCustomer(this, m_context, *m_customer))
        open(m_customer->id);
}

void DebtsScreen::receive()
{
    if (!m_customer)
        return;
    const auto name = m_customer->name;
    const auto paid = receiveInstallment(this, m_context, *m_customer);
    if (!paid)
        return;
    open(m_customer->id);
    const auto saved = tr("Cicilan %1 dari %2 tersimpan.").arg(formatRupiah(paid->amount, true), name);
    toast(this, saved + u' ' + (paid->left > 0 ? tr("Sisanya %1.").arg(formatRupiah(paid->left, true)) : tr("Kasbonnya lunas.")));
}

void DebtsScreen::correct()
{
    if (m_customer && correctDebtDialog(this, m_context, *m_customer))
        open(m_customer->id);
}

} // namespace ks
