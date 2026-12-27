#include "app/screens/shiftscreen.h"

#include "app/dialogs/cashmove.h"
#include "app/dialogs/openshift.h"
#include "app/google/googlesheets.h"
#include "app/language.h"
#include "app/reasons.h"
#include "app/receipt/shiftslip.h"
#include "app/ui/controls.h"
#include "app/ui/emptystate.h"
#include "app/ui/secondclick.h"
#include "app/ui/table.h"
#include "app/ui/toast.h"

#include <QCoreApplication>
#include <QGridLayout>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {
enum View { Now, Past };
enum Left { ClosedPage, NowPage, PastPage };
enum Right { IdlePage, CountPage, DetailsPage };
}

class ShiftSummary : public QFrame
{
    Q_DECLARE_TR_FUNCTIONS(ShiftSummary)
public:
    explicit ShiftSummary(const QString &prefix)
        : m_expectedLabel(makeLabel({}, "strong")), m_expected(makeLabel({}, "strong")), m_countedLabel(makeLabel({}, "strong")),
          m_counted(makeLabel({}, "strong")), m_differenceLabel(makeLabel({}, "strong")),
          m_difference(new FitLabel(34, 800)), m_counts(makeLabel({}, "note"))
    {
        setPanel(this, "quiet");
        m_expected->setObjectName(prefix + u"expected"_s);
        m_difference->setObjectName(prefix + u"difference"_s);
        m_expected->setAlignment(Qt::AlignRight);
        m_counted->setAlignment(Qt::AlignRight);
        m_difference->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        m_parts = new QVBoxLayout;
        m_parts->setSpacing(0);
        auto *expected = new QHBoxLayout;
        expected->addWidget(m_expectedLabel);
        expected->addWidget(m_expected, 1);
        auto *counted = new QHBoxLayout;
        counted->addWidget(m_countedLabel);
        counted->addWidget(m_counted, 1);
        auto *difference = new QHBoxLayout;
        difference->addWidget(m_differenceLabel);
        difference->addWidget(m_difference, 1);
        auto *layout = new QVBoxLayout(this);
        layout->setContentsMargins(18, 10, 18, 10);
        layout->setSpacing(2);
        layout->addLayout(m_parts);
        layout->addLayout(expected);
        layout->addLayout(counted);
        layout->addLayout(difference);
        layout->addWidget(m_counts);
    }

    void setShift(const Shift &shift, const std::optional<ShiftTotals> &totals, bool past)
    {
        delete std::exchange(m_list, nullptr);
        m_list = new QWidget;
        auto *rows = new QGridLayout(m_list);
        rows->setContentsMargins(0, 0, 0, 6);
        rows->setVerticalSpacing(1);
        const auto add = [rows](const QString &name, Rupiah amount) {
            const int row = rows->rowCount();
            rows->addWidget(makeLabel(name, "note"), row, 0);
            rows->addWidget(makeLabel(formatRupiah(amount), "note"), row, 1, Qt::AlignRight);
        };
        if (totals || past)
            add(tr("Modal awal"), shift.opening);
        if (totals) {
            add(tr("Penjualan tunai"), totals->sales);
            if (totals->installments > 0)
                add(tr("Cicilan tunai"), totals->installments);
            if (totals->in > 0)
                add(tr("Uang masuk"), totals->in);
            if (totals->out > 0)
                add(tr("Uang keluar"), -totals->out);
            if (totals->refunds > 0)
                add(tr("Uang dikembalikan"), -totals->refunds);
        }
        m_parts->addWidget(m_list);
        m_list->setVisible(rows->count() > 0);

        m_expectedLabel->setText(tr("Seharusnya"));
        m_expected->setText(formatRupiah(shift.expected));
        m_countedLabel->setText(tr("Hasil hitungan"));
        m_countedLabel->setVisible(past);
        m_counted->setText(formatRupiah(shift.counted));
        m_counted->setVisible(past);
        const auto [label, amount] = differenceText(shift.difference());
        m_differenceLabel->setText(label);
        m_difference->setText(amount);
        m_difference->setAlarm(shift.difference() < 0);
        m_counts->setVisible(shift.counts > 1);
        m_counts->setText(countedText(shift.counts));
    }

private:
    QVBoxLayout *m_parts;
    QWidget *m_list = nullptr;
    QLabel *m_expectedLabel;
    QLabel *m_expected;
    QLabel *m_countedLabel;
    QLabel *m_counted;
    QLabel *m_differenceLabel;
    FitLabel *m_difference;
    QLabel *m_counts;
};

ShiftScreen::ShiftScreen(AppContext &context, QWidget *parent)
    : Screen(parent), m_context(context), m_title(makeLabel({}, "title", this)), m_view(new Segmented(this, Segmented::Look::Quiet)),
      m_left(new QStackedWidget), m_closed(new EmptyState), m_past(new TablePanel), m_right(new QStackedWidget), m_idle(new EmptyState)
{
    m_view->setObjectName(u"shift.view"_s);
    m_closed->findChild<Button *>()->setObjectName(u"shift.open"_s);
    m_past->table()->setObjectName(u"shift.past"_s);
    auto *closed = makePanel("white");
    auto *middle = new QVBoxLayout(closed);
    middle->addWidget(m_closed);
    m_left->addWidget(closed);
    m_left->addWidget(buildNow());
    m_left->addWidget(m_past);

    auto *head = new QHBoxLayout;
    head->addWidget(m_title);
    head->addStretch();
    head->addWidget(m_view);
    auto *left = new QVBoxLayout;
    left->setContentsMargins(20, 18, 20, 18);
    left->setSpacing(14);
    left->addLayout(head);
    left->addWidget(m_left, 1);

    auto *sheet = makePanel("sheet", this);
    sheet->setFixedWidth(440);
    m_right->addWidget(m_idle);
    m_right->addWidget(buildCount());
    m_right->addWidget(buildDetails());
    auto *right = new QVBoxLayout(sheet);
    right->setContentsMargins(22, 18, 22, 20);
    right->addWidget(m_right);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(left, 1);
    layout->addWidget(sheet);

    connect(m_view, &Segmented::changed, this, [this](int view) {
        if (view == Now)
            showNow();
        else
            showPast({});
    });
    connect(m_closed, &EmptyState::actionClicked, this, &ShiftScreen::openRegister);
    connect(m_past->table(), &DataTable::picked, this, [this](qint64 id) { showDetails(id); });
    ShiftScreen::retranslate();
}

QWidget *ShiftScreen::buildNow()
{
    m_opened = makeLabel({}, "soft");
    m_opened->setWordWrap(true);
    m_movesTitle = makeLabel({}, "strong");
    m_add = new Button({}, nullptr, Button::Kind::White);
    m_add->setObjectName(u"shift.addCash"_s);
    m_moves = new TablePanel;
    m_moves->table()->setObjectName(u"shift.moves"_s);
    auto *head = new QHBoxLayout;
    head->addWidget(m_movesTitle);
    head->addStretch();
    head->addWidget(m_add);
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    layout->addWidget(m_opened);
    layout->addLayout(head);
    layout->addWidget(m_moves, 1);
    connect(m_add, &QPushButton::clicked, this, &ShiftScreen::addCash);
    return page;
}

QWidget *ShiftScreen::buildCount()
{
    m_countTitle = makeLabel({}, "title");
    m_amount = new MoneyEdit;
    m_amount->setObjectName(u"shift.counted"_s);
    m_amount->setProperty("size", "large");
    m_countField = new Field({}, m_amount);
    m_check = new Button({}, nullptr, Button::Kind::Main);
    m_check->setObjectName(u"shift.check"_s);
    m_check->setFixedHeight(50);
    m_hint = makeLabel({}, "soft");
    m_hint->setWordWrap(true);
    m_result = new ShiftSummary(u"shift."_s);
    m_note = new QLineEdit;
    m_note->setObjectName(u"shift.note"_s);
    m_note->setMaxLength(120);
    m_noteField = new Field({}, m_note);
    m_close = new Button({}, nullptr, Button::Kind::Main);
    m_close->setObjectName(u"shift.close"_s);
    m_close->setFixedHeight(50);

    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    layout->addWidget(m_countTitle);
    layout->addWidget(m_countField);
    layout->addWidget(m_check);
    layout->addWidget(m_hint);
    layout->addWidget(m_result);
    layout->addWidget(m_noteField);
    layout->addStretch();
    layout->addWidget(m_close);

    connect(m_amount, &QLineEdit::textEdited, this, [this] {
        m_countField->setError({});
        if (m_counted) {
            m_counted.reset();
            showNow();
        }
    });
    connect(m_amount, &QLineEdit::returnPressed, this, [this] {
        if (!m_amount->isBlank())
            check();
    });
    connect(m_check, &QPushButton::clicked, this, &ShiftScreen::check);
    connect(m_close, &QPushButton::clicked, this, &ShiftScreen::closeRegister);
    return page;
}

QWidget *ShiftScreen::buildDetails()
{
    m_pastTitle = makeLabel({}, "title");
    m_pastOpened = makeLabel({}, "soft");
    m_pastClosed = makeLabel({}, "soft");
    m_pastResult = new ShiftSummary(u"past."_s);
    m_pastNote = makeLabel({}, "soft");
    m_print = new Button({}, nullptr, Button::Kind::Main);
    m_print->setObjectName(u"shift.print"_s);
    m_print->setFixedHeight(50);
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    layout->addWidget(m_pastTitle);
    for (auto *label : {m_pastOpened, m_pastClosed, m_pastNote})
        label->setWordWrap(true);
    layout->addWidget(m_pastOpened);
    layout->addWidget(m_pastClosed);
    layout->addWidget(m_pastResult);
    layout->addWidget(m_pastNote);
    layout->addStretch();
    layout->addWidget(m_print);
    connect(m_print, &QPushButton::clicked, this, [this] {
        const auto id = m_past->table()->selected();
        if (!id)
            return;
        if (m_context.settings().receipt().printerName.isEmpty())
            return toast(this, errorText({ErrorCode::PrinterNotSet}));
        print(*id);
        ignoreSecondClick();
        toast(this, tr("Slipnya dikirim ke printer."));
    });
    return page;
}

void ShiftScreen::refresh()
{
    const auto shift = m_context.shifts().current();
    const bool same = m_counted && shift && shift->id == m_counted->id && shift->expected == m_counted->expected && m_counter == m_context.user->id;
    if (!same)
        forgetCount();
    m_view->setCurrent(Now);
    showNow();
    (m_counted ? m_note : m_amount)->setFocus();
}

void ShiftScreen::retranslate()
{
    Screen::retranslate();
    m_title->setText(tr("Tutup kasir"));
    m_view->setAccessibleName(tr("Yang ditampilkan"));
    m_view->setOptions({tr("Sekarang"), tr("Sebelumnya")});
    m_closed->setContent(tr("Kasir belum dibuka"),
                         tr("Hitung uang di laci, lalu isi modal awalnya. Penjualan sebelum itu tetap tersimpan, tapi uangnya tidak ikut dihitung."),
                         tr("Buka kasir"));
    m_idle->setContent(tr("Belum ada hitungan"), tr("Waktu mau tutup, hitung uang di laci dan isi hasilnya di sini."));
    m_movesTitle->setText(tr("Uang masuk dan keluar"));
    m_add->setLabel(tr("Catat"));
    m_moves->table()->setAccessibleName(tr("Uang masuk dan keluar"));
    m_moves->table()->setColumns({{tr("Jam"), 80}, {tr("Keterangan")}, {tr("Oleh"), 120}, {tr("Jumlah"), 150, Qt::AlignRight}});
    m_past->table()->setAccessibleName(tr("Tutup kasir sebelumnya"));
    m_past->table()->setColumns({{tr("Ditutup"), 150}, {tr("Oleh")}, {tr("Hasil hitungan"), 150, Qt::AlignRight}, {tr("Selisih"), 160, Qt::AlignRight}});
    m_countTitle->setText(tr("Uang di laci"));
    m_countField->setLabel(tr("Hasil hitungan"));
    m_check->setLabel(tr("Lihat selisih"));
    m_hint->setText(tr("Hitung semua uang di laci, termasuk modal awalnya. Yang seharusnya ada baru tampil sesudahnya."));
    m_noteField->setLabel(tr("Catatan"));
    m_note->setPlaceholderText(tr("Boleh dikosongkan"));
    m_close->setLabel(tr("Tutup kasir"));
    m_print->setLabel(tr("Cetak slip"));
    if (!m_context.user)
        return;
    if (m_view->current() == Now)
        showNow();
    else
        showPast(m_past->table()->selected());
}

QString ShiftScreen::when(const QDateTime &at) const
{
    const auto today = m_context.clock().now().date();
    return at.date() == today ? uiTime(at) : uiDayMonth(at.date(), today) + u' ' + uiTime(at);
}

void ShiftScreen::showNow()
{
    const auto shift = m_context.shifts().current();
    m_left->setCurrentIndex(shift ? NowPage : ClosedPage);
    m_right->setCurrentIndex(shift ? CountPage : IdlePage);
    if (!shift)
        return;
    m_opened->setText(tr("Dibuka %1 oleh %2, modal awal %3").arg(when(shift->openedAt), shift->openedBy, formatRupiah(shift->opening)));
    auto moves = m_context.shifts().handMoves(shift->id);
    std::reverse(moves.begin(), moves.end());
    QList<TableRow> rows;
    for (const auto &move : moves)
        rows << TableRow{move.id, {{when(move.at)}, {move.note, TableCell::Look::Strong}, {move.userName}, {formatRupiah(move.amount), TableCell::Look::Strong}}};
    m_moves->setRows(rows, tr("Belum ada catatan"), tr("Catat uang yang diambil atau ditambahkan ke laci di luar penjualan."));

    const bool counted = m_counted.has_value();
    m_check->setVisible(!counted);
    m_hint->setVisible(!counted);
    m_result->setVisible(counted);
    m_noteField->setVisible(counted);
    m_close->setEnabled(counted);
    if (counted)
        m_result->setShift(*m_counted, m_context.isOwner() ? std::optional(m_context.shifts().totals(shift->id)) : std::nullopt, false);
}

void ShiftScreen::showPast(std::optional<qint64> id)
{
    QList<TableRow> rows;
    for (const auto &shift : m_context.shifts().closed(m_context.isOwner() ? 60 : 1)) {
        const auto [label, amount] = differenceText(shift.difference());
        const bool exact = shift.difference() == 0;
        rows << TableRow{shift.id,
                         {{when(*shift.closedAt), TableCell::Look::Strong},
                          {shift.closedBy},
                          {formatRupiah(shift.counted)},
                          {exact ? amount : label + u' ' + amount, exact ? TableCell::Look::Soft : TableCell::Look::Strong}}};
    }
    m_past->setRows(rows, tr("Belum pernah ditutup"), tr("Hasil Tutup kasir tersimpan di sini dan bisa dicetak lagi."));
    auto *table = m_past->table();
    if (!id && !rows.isEmpty())
        id = rows.first().id;
    table->select(id);
    m_left->setCurrentIndex(PastPage);
    showDetails(table->selected());
}

void ShiftScreen::showDetails(std::optional<qint64> id)
{
    const auto shift = id ? m_context.shifts().shift(*id) : std::nullopt;
    m_right->setCurrentIndex(shift ? DetailsPage : IdlePage);
    if (!shift)
        return;
    m_pastTitle->setText(tr("Kasir, %1").arg(uiDate(shift->openedAt.date())));
    m_pastOpened->setText(tr("Dibuka %1 oleh %2").arg(when(shift->openedAt), shift->openedBy));
    m_pastClosed->setText(tr("Ditutup %1 oleh %2").arg(when(*shift->closedAt), shift->closedBy));
    m_pastResult->setShift(*shift, m_context.isOwner() ? std::optional(m_context.shifts().totals(shift->id)) : std::nullopt, true);
    m_pastNote->setVisible(!shift->note.isEmpty());
    m_pastNote->setText(tr("Catatan: %1").arg(shift->note));
}

void ShiftScreen::openRegister()
{
    if (openShiftDialog(this, m_context))
        refresh();
}

void ShiftScreen::addCash()
{
    if (!cashMoveDialog(this, m_context))
        return;
    m_counted.reset();
    showNow();
    m_amount->setFocus();
}

void ShiftScreen::check()
{
    if (m_counted)
        return;
    const auto counted = m_amount->isBlank() ? Result<ShiftCount>(ErrorCode::AmountRequired)
                                             : m_context.shifts().count(m_amount->value(), m_context.actor());
    if (!counted.ok()) {
        m_countField->setError(errorText(counted.error()));
        m_amount->setFocus();
        return;
    }
    m_counted = m_context.shifts().current();
    m_counted->counted = m_amount->value();
    m_counter = m_context.user->id;
    showNow();
    m_note->setFocus();
}

void ShiftScreen::forgetCount()
{
    m_counted.reset();
    m_amount->clear();
    m_note->clear();
    m_countField->setError({});
}

void ShiftScreen::closeRegister()
{
    if (!m_counted)
        return;
    const auto shift = *m_counted;
    if (const auto closed = m_context.shifts().close(shift.counted, shift.expected, m_note->text(), m_context.actor()); !closed.ok()) {
        m_counted.reset();
        showNow();
        m_countField->setError(errorText(closed.error()));
        return;
    }
    forgetCount();
    m_context.google().registerClosed(shift.id);
    if (const auto settings = m_context.settings().receipt(); settings.autoPrint && !settings.printerName.isEmpty())
        print(shift.id);
    m_view->setCurrent(Past);
    showPast(shift.id);
    m_past->table()->setFocus(); // Enter kedua jangan mencetak slip lagi
    ignoreSecondClick();
    const auto missing = shift.difference();
    const auto result = missing == 0 ? tr("Uangnya pas.") : (missing < 0 ? tr("Kurang %1.") : tr("Lebih %1.")).arg(formatRupiah(qAbs(missing), true));
    toast(this, tr("Kasir ditutup.") + u' ' + result);
}

void ShiftScreen::print(qint64 id)
{
    const auto &shifts = m_context.shifts();
    const auto shift = shifts.shift(id);
    if (!shift)
        return;
    const auto settings = m_context.settings().receipt();
    m_context.printer().printSlip(ShiftSlip(m_context.settings().shop(), *shift, shifts.handMoves(id),
                                            m_context.isOwner() ? std::optional(shifts.totals(id)) : std::nullopt, settings.paperMm),
                                  settings);
}

} // namespace ks
