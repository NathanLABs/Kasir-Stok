#include "app/screens/stockscreen.h"

#include "app/dialogs/confirm.h"
#include "app/dialogs/unsaved.h"
#include "app/language.h"
#include "app/reasons.h"
#include "app/ui/controls.h"
#include "app/ui/emptystate.h"
#include "app/ui/table.h"
#include "app/ui/toast.h"

#include <QApplication>
#include <QComboBox>
#include <QScrollBar>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kPage = 200;

QString amount(Milli qty, const QString &unit)
{
    return formatQty(qty) + u' ' + unit;
}

QString change(const StockMove &move)
{
    return (move.qty > 0 ? u"+"_s : u"\u2212"_s) + amount(qAbs(move.qty), move.unitName);
}

// Hari ini cukup jamnya, tahun ini tanpa tahunnya.
QString whenText(const QDateTime &at, const QDate &today)
{
    if (at.date() == today)
        return uiTime(at);
    return at.date().year() == today.year() ? at.date().toString(u"dd/MM "_s) + uiTime(at) : uiShortDate(at.date());
}

} // namespace

StockScreen::StockScreen(AppContext &context, QWidget *parent)
    : Screen(parent), m_context(context), m_title(makeLabel({}, "title", this)), m_modes(new Segmented(this, Segmented::Look::Quiet)),
      m_search(new SearchField(SearchField::Look::Small, {}, this)), m_lists(new QStackedWidget(this)), m_history(new TablePanel),
      m_choices(new TablePanel)
{
    m_modes->setObjectName(u"stock.mode"_s);
    m_modes->setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    m_search->edit()->setObjectName(u"stock.search"_s);
    m_history->table()->setObjectName(u"stock.history"_s);
    m_choices->table()->setObjectName(u"stock.pick"_s);
    m_choices->table()->setChooser(true);
    m_lists->addWidget(m_history);
    m_lists->addWidget(m_choices);

    auto *head = new QHBoxLayout;
    head->addWidget(m_title);
    head->addStretch();
    head->addWidget(m_modes);
    auto *left = new QVBoxLayout;
    left->setContentsMargins(20, 18, 20, 18);
    left->setSpacing(14);
    left->addLayout(head);
    left->addWidget(m_search);
    left->addWidget(m_lists, 1);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(left, 1);
    layout->addWidget(buildSheet());

    connect(m_modes, &Segmented::changed, this, [this](int index) {
        if (canLeave())
            setMode(Mode(index));
        else
            m_modes->setCurrent(int(m_mode));
    });
    connect(m_search->edit(), &QLineEdit::textChanged, this, &StockScreen::searchChanged);
    connect(m_search->edit(), &QLineEdit::returnPressed, this, &StockScreen::searchEntered);
    connect(m_choices->table(), &DataTable::picked, this, [this](qint64 id) {
        choose(id);
        m_choices->table()->select({}); // kalau tidak jadi pindah, barangnya tidak tampak terpilih dan bisa diklik lagi
    });
    connect(m_history->table()->verticalScrollBar(), &QScrollBar::valueChanged, this, [this](int value) {
        if (m_more && value == m_history->table()->verticalScrollBar()->maximum())
            QMetaObject::invokeMethod(this, &StockScreen::loadMore, Qt::QueuedConnection);
    });
    StockScreen::retranslate();
    reset();
}

QWidget *StockScreen::buildSheet()
{
    m_sheet = makePanel("sheet", this);
    m_sheet->setObjectName(u"stock.sheet"_s);
    m_sheet->setFixedWidth(440);
    m_nothing = new EmptyState;
    auto *form = new QWidget;
    m_sheetTitle = makeLabel({}, "title");
    m_name = makeLabel({});
    m_name->setStyleSheet(u"font-size: 18px; font-weight: 700"_s);
    m_name->setWordWrap(true);
    m_current = makeLabel({}, "soft");
    m_forms = new QStackedWidget;
    m_forms->addWidget(buildReceive());
    m_forms->addWidget(buildCorrect());

    m_effectBox = makePanel("quiet");
    m_effect = makeLabel({});
    m_effect->setObjectName(u"stock.effect"_s);
    m_effect->setWordWrap(true);
    m_warningBox = makePanel("warn");
    m_warning = makeLabel({});
    m_warning->setWordWrap(true);
    for (const auto &[box, label] : {std::pair(m_effectBox, m_effect), std::pair(m_warningBox, m_warning)}) {
        auto *inside = new QVBoxLayout(box);
        inside->setContentsMargins(16, 12, 16, 12);
        inside->addWidget(label);
    }
    m_error = makeLabel({}, "error");
    m_error->setObjectName(u"stock.error"_s);
    m_error->setWordWrap(true);
    m_save = new Button({}, nullptr, Button::Kind::Main);
    m_save->setObjectName(u"stock.save"_s);
    m_save->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_back = new Button;
    m_back->setObjectName(u"stock.back"_s);
    auto *actions = new QHBoxLayout;
    actions->setSpacing(10);
    for (auto *button : {m_save, m_back})
        button->setFixedHeight(50);
    actions->addWidget(m_save, 1);
    actions->addWidget(m_back);

    auto *layout = new QVBoxLayout(form);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);
    layout->addWidget(m_sheetTitle);
    auto *item = new QVBoxLayout;
    item->setSpacing(0);
    item->addWidget(m_name);
    item->addWidget(m_current);
    layout->addLayout(item);
    layout->addWidget(m_forms);
    layout->addWidget(m_effectBox);
    layout->addWidget(m_warningBox);
    layout->addStretch();
    layout->addWidget(m_error);
    layout->addLayout(actions);

    m_pages = new QStackedWidget;
    m_pages->addWidget(m_nothing);
    m_pages->addWidget(form);
    auto *outer = new QVBoxLayout(m_sheet);
    outer->setContentsMargins(22, 18, 22, 20);
    outer->addWidget(m_pages);

    connect(m_save, &QPushButton::clicked, this, &StockScreen::save);
    connect(m_back, &QPushButton::clicked, this, [this] {
        if (canLeave())
            reset();
    });
    for (auto *edit : {static_cast<QLineEdit *>(m_qty), static_cast<QLineEdit *>(m_cost), static_cast<QLineEdit *>(m_actual),
                       static_cast<QLineEdit *>(m_unitCost), m_note})
        connect(edit, &QLineEdit::textChanged, this, &StockScreen::sync);
    connect(m_unit, &Segmented::changed, this, &StockScreen::sync);
    connect(m_costMode, &Segmented::changed, this, &StockScreen::sync);
    connect(m_reason, &QComboBox::currentIndexChanged, this, &StockScreen::sync);
    connect(m_qty, &QLineEdit::returnPressed, m_cost, qOverload<>(&QWidget::setFocus));
    connect(m_cost, &QLineEdit::returnPressed, this, &StockScreen::save);
    connect(m_actual, &QLineEdit::returnPressed, m_reason, qOverload<>(&QWidget::setFocus));
    connect(m_unitCost, &QLineEdit::returnPressed, m_reason, qOverload<>(&QWidget::setFocus));
    connect(m_note, &QLineEdit::returnPressed, this, &StockScreen::save);
    return m_sheet;
}

QWidget *StockScreen::buildReceive()
{
    auto *form = new QWidget;
    m_qty = new QtyEdit;
    m_qty->setObjectName(u"stock.qty"_s);
    m_qty->setProperty("size", "large");
    m_qtyField = new Field({}, m_qty);
    m_unit = new Segmented;
    m_unit->setObjectName(u"stock.unit"_s);
    m_cost = new MoneyEdit;
    m_cost->setObjectName(u"stock.cost"_s);
    m_cost->setProperty("size", "large");
    m_costField = new Field({}, m_cost);
    m_costMode = new Segmented;
    m_costMode->setObjectName(u"stock.costMode"_s);
    auto *layout = new QVBoxLayout(form);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(8);
    layout->addWidget(m_qtyField);
    layout->addWidget(m_unit);
    layout->addSpacing(4);
    layout->addWidget(m_costField);
    layout->addWidget(m_costMode);
    layout->addStretch();
    return form;
}

QWidget *StockScreen::buildCorrect()
{
    auto *form = new QWidget;
    m_actual = new QtyEdit;
    m_actual->setObjectName(u"stock.actual"_s);
    m_actual->setZeroAllowed(true); // semuanya habis, rusak, atau hilang
    m_actual->setProperty("size", "large");
    m_actualField = new Field({}, m_actual);
    m_unitCost = new MoneyEdit;
    m_unitCost->setObjectName(u"stock.unitCost"_s);
    m_unitCostField = new Field({}, m_unitCost);
    m_reason = new ComboBox;
    m_reason->setObjectName(u"stock.reason"_s);
    m_reasonField = new Field({}, m_reason);
    m_note = new QLineEdit;
    m_note->setObjectName(u"stock.note"_s);
    m_note->setMaxLength(120);
    m_noteField = new Field({}, m_note);
    auto *layout = new QVBoxLayout(form);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    for (auto *field : {m_actualField, m_unitCostField, m_reasonField, m_noteField})
        layout->addWidget(field);
    layout->addStretch();
    return form;
}

void StockScreen::refresh()
{
    m_mode = Mode::Receive;
    m_modes->setCurrent(0);
    setMode(Mode::Receive);
}

void StockScreen::retranslate()
{
    Screen::retranslate();
    m_title->setText(tr("Stok"));
    m_modes->setAccessibleName(tr("Bagian stok"));
    m_modes->setOptions({tr("Barang masuk"), tr("Koreksi"), tr("Riwayat")});
    m_history->table()->setAccessibleName(tr("Riwayat stok"));
    m_history->table()->setColumns({{tr("Waktu"), 112},
                                    {tr("Barang")},
                                    {tr("Perubahan"), 150, Qt::AlignRight},
                                    {tr("Sisa"), 82, Qt::AlignRight},
                                    {tr("Alasan"), 180},
                                    {tr("Oleh"), 200, Qt::AlignLeft, 900}});
    m_choices->table()->setAccessibleName(tr("Pilih barang"));
    m_choices->table()->setColumns({{tr("Nama barang")}, {tr("Stok"), 150}, {tr("Modal rata-rata"), 150, Qt::AlignRight}});
    m_nothing->setContent(tr("Pilih barangnya dulu"), tr("Scan barcodenya, atau cari namanya di kolom pencarian."));
    m_qtyField->setLabel(tr("Banyaknya"));
    m_unit->setAccessibleName(tr("Satuan"));
    m_costField->setLabel(tr("Harga beli"));
    m_costMode->setAccessibleName(tr("Harga beli untuk"));
    m_reasonField->setLabel(tr("Alasan"));
    const int reason = qMax(0, m_reason->currentIndex());
    {
        const QSignalBlocker quiet(m_reason);
        m_reason->clear();
        for (const auto r : {CorrectionReason::Damaged, CorrectionReason::Lost, CorrectionReason::Expired, CorrectionReason::Miscount,
                             CorrectionReason::OwnUse, CorrectionReason::Other})
            m_reason->addItem(correctionReasonText(r), int(r));
        m_reason->setCurrentIndex(reason);
    }
    m_back->setLabel(tr("Kembali"));
    m_search->edit()->setAccessibleName(tr("Scan atau cari barang"));
    sync();
    if (m_context.user && m_context.isOwner())
        showMoves();
}

void StockScreen::setMode(Mode mode)
{
    m_mode = mode;
    m_sheet->setVisible(mode != Mode::History);
    m_forms->setCurrentIndex(mode == Mode::Correct ? 1 : 0);
    reset();
    fillHistory();
}

void StockScreen::reset()
{
    m_item.reset();
    for (auto *edit : {static_cast<QLineEdit *>(m_qty), static_cast<QLineEdit *>(m_cost), static_cast<QLineEdit *>(m_actual),
                       static_cast<QLineEdit *>(m_unitCost), m_note})
        edit->clear();
    m_costMode->setCurrent(0);
    m_reason->setCurrentIndex(0);
    m_pages->setCurrentIndex(0);
    m_search->edit()->clear();
    m_search->edit()->setPlaceholderText(m_mode == Mode::History ? tr("Scan atau cari barang untuk menyaring riwayatnya") : tr("Scan atau cari barang"));
    m_search->edit()->setFocus();
}

void StockScreen::searchChanged()
{
    const auto text = m_search->edit()->text().simplified();
    if (m_mode == Mode::History) {
        fillHistory();
        return;
    }
    if (text.isEmpty()) {
        m_lists->setCurrentWidget(m_history);
        return;
    }
    QList<TableRow> rows;
    for (const auto &item : m_context.catalog().list(ItemFilter::All, text))
        rows << TableRow{item.id,
                         {{item.name, TableCell::Look::Strong},
                          {amount(item.stockQty, item.base().name)},
                          {item.hasCost ? formatRupiah(item.averageCost) : u"-"_s}}};
    m_choices->table()->select({});
    m_choices->setRows(rows, tr("Tidak ada barang yang cocok"), tr("Cek ejaannya. Barang baru ditambah lewat menu Barang."));
    m_lists->setCurrentWidget(m_choices);
}

void StockScreen::searchEntered()
{
    const auto text = m_search->edit()->text().simplified();
    if (text.isEmpty() || m_mode == Mode::History)
        return;
    if (m_context.catalog().findBarcode(text)) {
        m_search->edit()->clear();
        scan(text);
    } else if (m_choices->table()->rowCount() > 0) {
        choose(m_choices->table()->idAt(0));
    }
}

void StockScreen::fillHistory()
{
    m_moves.clear();
    m_more = true;
    loadMore();
    m_history->table()->scrollToTop();
    m_lists->setCurrentWidget(m_history);
}

void StockScreen::loadMore()
{
    if (!m_more)
        return;
    MoveFilter filter;
    if (m_mode == Mode::History)
        filter.text = m_search->edit()->text().simplified();
    const auto page = m_context.stock().history(filter, kPage, int(m_moves.size()));
    m_more = page.size() == kPage;
    m_moves << page;
    showMoves();
}

void StockScreen::showMoves()
{
    const auto today = m_context.clock().now().date();
    QList<TableRow> rows;
    rows.reserve(m_moves.size());
    for (const auto &move : m_moves) {
        const auto time = whenText(move.at, today);
        const auto by = move.approvedByName.isEmpty() || move.approvedByName == move.userName
            ? move.userName : tr("%1, izin %2").arg(move.userName, move.approvedByName);
        rows << TableRow{move.id,
                         {{time},
                          {move.itemName, TableCell::Look::Strong},
                          {change(move), TableCell::Look::Strong},
                          {formatQty(move.balance)},
                          {moveReasonText(move)},
                          {by}}};
    }
    if (m_mode == Mode::History && !m_search->edit()->text().simplified().isEmpty())
        m_history->setRows(rows, tr("Belum ada perubahan stok yang cocok"), tr("Coba nama barang lain."));
    else
        m_history->setRows(rows, tr("Belum ada perubahan stok"), tr("Barang masuk, penjualan, dan koreksi tercatat di sini."));
}

void StockScreen::scan(const QString &code)
{
    if (QApplication::activeModalWidget())
        return;
    const auto hit = m_context.catalog().findBarcode(code);
    const auto item = hit ? m_context.catalog().item(hit->itemId) : std::nullopt;
    if (!item) {
        toast(this, tr("Barcode %1 belum terdaftar. Tambah barangnya lewat menu Barang.").arg(code));
    } else if (m_mode == Mode::History) {
        m_search->edit()->setText(item->name);
    } else if (hit->archived) {
        toast(this, errorText({ErrorCode::ItemArchived, {item->name}}));
    } else {
        choose(hit->itemId, hit->unitId);
    }
}

void StockScreen::choose(qint64 itemId, std::optional<qint64> unitId)
{
    if (!canLeave())
        return;
    reset();
    m_item = m_context.catalog().item(itemId);
    if (!m_item)
        return;
    QStringList units;
    int chosen = 0;
    for (int i = 0; i < m_item->units.size(); ++i) {
        units << m_item->units[i].name;
        if (m_item->units[i].id == unitId)
            chosen = i;
    }
    m_unit->setOptions(units);
    m_unit->setCurrent(chosen);
    m_unit->setVisible(units.size() > 1);
    m_actual->setKind(m_item->kind);
    m_unitCostField->setVisible(!m_item->hasCost);
    m_name->setText(m_item->name);
    m_pages->setCurrentIndex(1);
    m_lists->setCurrentWidget(m_history);
    sync();
    (m_mode == Mode::Receive ? m_qty : m_actual)->setFocus();
}

const ItemUnit &StockScreen::unit() const
{
    return m_item->units[qBound(0, m_unit->current(), int(m_item->units.size()) - 1)];
}

std::optional<Rupiah> StockScreen::totalCost() const
{
    if (m_cost->isBlank())
        return {};
    return m_costMode->current() == 1 ? mulDivRound(m_cost->value(), m_qty->value().value_or(0), 1000) : m_cost->value();
}

void StockScreen::sync()
{
    m_error->hide();
    m_sheetTitle->setText(m_mode == Mode::Correct ? tr("Koreksi stok") : tr("Barang masuk"));
    m_save->setLabel(m_mode == Mode::Correct ? tr("Simpan koreksi") : tr("Simpan barang masuk"));
    QString effect, warning;
    if (m_item) {
        const auto &base = m_item->base().name;
        m_qty->setKind(unit().isBase ? m_item->kind : SellKind::Count); // kemasan selalu utuh
        m_costMode->setOptions({tr("Semuanya"), tr("Per %1").arg(unit().name)});
        m_actualField->setLabel(tr("Jumlah sebenarnya di rak (%1)").arg(base));
        m_unitCostField->setLabel(tr("Harga modal per %1").arg(base));
        m_noteField->setLabel(m_reason->currentData().toInt() == int(CorrectionReason::Other) ? tr("Tulis alasannya") : tr("Catatan (boleh kosong)"));
        const auto now = amount(m_item->stockQty, base);
        m_current->setText(m_mode == Mode::Correct ? tr("Catatan aplikasi %1").arg(now) : tr("Stok sekarang %1").arg(now));

        const auto cost = totalCost();
        if (m_mode == Mode::Receive && cost) {
            if (const auto after = m_context.stock().previewReceive(m_item->id, unit().id, m_qty->value().value_or(0), *cost)) {
                if (m_costMode->current() == 1)
                    effect = tr("Total beli %1.").arg(formatRupiah(*cost, true)) + u' ';
                effect += tr("Stoknya menjadi %1.").arg(amount(after->stockQty, base)) + u' ';
                const auto average = formatRupiah(after->averageCost);
                if (!m_item->hasCost)
                    effect += tr("Modal rata-rata %1 per %2.").arg(average, base);
                else if (after->averageCost == m_item->averageCost)
                    effect += tr("Modal rata-rata tetap %1 per %2.").arg(average, base);
                else
                    effect += tr("Modal rata-rata %1 menjadi %2 per %3.").arg(formatRupiah(m_item->averageCost), average, base);
                if (after->averageCost > m_item->base().price)
                    warning = tr("Harga jualnya %1, di bawah modal yang baru.").arg(formatRupiah(m_item->base().price));
            }
        } else if (const auto actual = m_actual->value(); m_mode == Mode::Correct && actual) {
            const auto difference = *actual - m_item->stockQty;
            effect = difference == 0  ? tr("Sama dengan catatan")
                     : difference > 0 ? tr("Bertambah %1").arg(amount(difference, base))
                                      : tr("Berkurang %1").arg(amount(-difference, base));
        }
    }
    m_effect->setText(effect);
    m_effectBox->setVisible(!effect.isEmpty());
    m_warning->setText(warning);
    m_warningBox->setVisible(!warning.isEmpty());
}

bool StockScreen::isDirty() const
{
    if (!m_item)
        return false;
    if (m_mode == Mode::Receive)
        return !m_qty->text().isEmpty() || !m_cost->text().isEmpty();
    return !m_actual->text().isEmpty() || !m_unitCost->text().isEmpty() || !m_note->text().isEmpty();
}

bool StockScreen::canLeave()
{
    if (!isDirty())
        return true;
    switch (askUnsaved(this, m_mode == Mode::Receive ? tr("Simpan dulu barang masuk untuk %1?").arg(m_item->name)
                                                     : tr("Simpan dulu koreksi untuk %1?").arg(m_item->name))) {
    case Unsaved::Save:
        return save();
    case Unsaved::Discard:
        reset();
        return true;
    case Unsaved::Stay:
        break;
    }
    return false;
}

bool StockScreen::save()
{
    if (!m_item)
        return true;
    return m_mode == Mode::Correct ? correct() : receive();
}

bool StockScreen::receive()
{
    const auto qty = m_qty->value();
    if (!qty || *qty <= 0)
        return refuse(m_qty, {ErrorCode::InvalidQty});
    const auto cost = totalCost();
    if (!cost)
        return refuse(m_cost, {ErrorCode::CostRequired});
    // Isian yang salah dijelaskan oleh receive(); yang benar tetapi janggal ditanyakan dulu.
    if (m_context.stock().previewReceive(m_item->id, unit().id, *qty, *cost)
        && !confirmCost(this, *m_item, mulDivRound(*cost, 1000, mulDivRound(*qty, unit().factor, 1000))))
        return askAgain(m_cost);
    const auto name = m_item->name, base = m_item->base().name;
    const auto before = m_item->stockQty;
    const auto done = m_context.stock().receive(m_item->id, unit().id, *qty, *cost, m_context.actor());
    if (!done.ok())
        return refuse(done.error().code == ErrorCode::CostTooHigh ? static_cast<QWidget *>(m_cost) : m_qty, done.error());
    const auto after = m_context.catalog().item(m_item->id)->stockQty;
    saved(tr("%1 bertambah %2. Stoknya sekarang %3.").arg(name, amount(after - before, base), amount(after, base)));
    return true;
}

bool StockScreen::correct()
{
    const auto actual = m_actual->value();
    if (!actual)
        return refuse(m_actual, {ErrorCode::InvalidQty});
    const auto reason = CorrectionReason(m_reason->currentData().toInt());
    const auto cost = m_item->hasCost || m_unitCost->isBlank() ? std::nullopt : std::optional(m_unitCost->value());
    if (cost && *cost <= kMaxPrice && !confirmCost(this, *m_item, *cost))
        return askAgain(m_unitCost);
    const auto done = m_context.stock().correctTo(m_item->id, *actual, reason, m_note->text(), cost, m_context.actor());
    if (!done.ok()) {
        const auto code = done.error().code;
        const bool aboutCost = code == ErrorCode::CostRequired || code == ErrorCode::CostTooHigh;
        return refuse(code == ErrorCode::NoteRequired ? m_note : aboutCost ? static_cast<QWidget *>(m_unitCost) : m_actual, done.error());
    }
    saved(tr("Stok %1 sekarang %2.").arg(m_item->name, amount(*actual, m_item->base().name)));
    return true;
}

bool StockScreen::askAgain(QWidget *editor)
{
    editor->setFocus();
    static_cast<QLineEdit *>(editor)->selectAll();
    return false;
}

bool StockScreen::refuse(QWidget *editor, const Error &error)
{
    askAgain(editor);
    m_error->setText(errorText(error));
    m_error->show();
    return false;
}

void StockScreen::saved(const QString &message)
{
    toast(this, message);
    reset();
    fillHistory();
    emit stockChanged();
}

} // namespace ks
