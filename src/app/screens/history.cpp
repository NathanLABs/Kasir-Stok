#include "app/screens/history.h"

#include "app/dialogs/pickdate.h"
#include "app/dialogs/returnsale.h"
#include "app/dialogs/voidsale.h"
#include "app/language.h"
#include "app/reasons.h"
#include "app/receipt/receiptview.h"
#include "app/ui/controls.h"
#include "app/ui/secondclick.h"
#include "app/ui/table.h"
#include "app/ui/theme.h"
#include "app/ui/toast.h"

#include <QDir>
#include <QFileDialog>
#include <QGridLayout>
#include <QStandardPaths>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

namespace {

QString askPdfPath(QWidget *parent, const QString &suggested)
{
    const auto folder = QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
    return QFileDialog::getSaveFileName(parent, {}, QDir(folder).filePath(suggested), u"PDF (*.pdf)"_s);
}

} // namespace

HistoryScreen::HistoryScreen(AppContext &context, QWidget *parent)
    : Screen(parent), m_context(context), m_choosePath([this](const QString &suggested) { return askPdfPath(this, suggested); }),
      m_today(new Button({}, this, Button::Kind::Chip)), m_yesterday(new Button({}, this, Button::Kind::Chip)),
      m_pick(new Button({}, this, Button::Kind::Chip)), m_search(new SearchField(SearchField::Look::Small, {}, this)),
      m_list(new TablePanel(this)), m_summary(makeLabel({}, "strong", this))
{
    m_today->setObjectName(u"history.today"_s);
    m_yesterday->setObjectName(u"history.yesterday"_s);
    m_pick->setObjectName(u"history.pick"_s);
    m_search->edit()->setObjectName(u"history.search"_s);
    m_list->table()->setObjectName(u"history.table"_s);

    auto *top = new QHBoxLayout;
    top->setSpacing(8);
    for (auto *chip : {m_today, m_yesterday, m_pick})
        top->addWidget(chip);
    top->addSpacing(2);
    top->addWidget(m_search, 1);
    auto *left = new QVBoxLayout;
    left->setContentsMargins(20, 18, 20, 18);
    left->setSpacing(14);
    left->addLayout(top);
    left->addWidget(m_list, 1);
    left->addWidget(m_summary);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(left, 1);
    layout->addWidget(buildReceipt());

    connect(m_today, &QPushButton::clicked, this, [this] { setDay(Day::Today); });
    connect(m_yesterday, &QPushButton::clicked, this, [this] { setDay(Day::Yesterday); });
    connect(m_pick, &QPushButton::clicked, this, &HistoryScreen::pickDate);
    connect(m_search->edit(), &QLineEdit::textChanged, this, [this] {
        m_list->table()->select({});
        fill();
    });
    connect(m_list->table(), &DataTable::picked, this, [this](qint64 id) {
        m_choice.remember(m_search->edit()->text().simplified(), id);
        showSale(id);
    });
    connect(m_paper, &Segmented::changed, this, [this] { showSale(m_list->table()->selected()); });
    connect(m_reprint, &QPushButton::clicked, this, &HistoryScreen::reprint);
    connect(m_pdf, &QPushButton::clicked, this, &HistoryScreen::savePdf);
    connect(m_return, &QPushButton::clicked, this, &HistoryScreen::returnGoods);
    connect(m_void, &QPushButton::clicked, this, &HistoryScreen::voidSale);
    connect(&m_context.printer(), &ReceiptPrinter::finished, this, [this](qint64 id) {
        if (isVisible() && m_receipt && m_receipt->saleId == id)
            showSale(id);
    });
    HistoryScreen::retranslate();
}

QWidget *HistoryScreen::buildReceipt()
{
    auto *sheet = makePanel("tint", this);
    sheet->setFixedWidth(440);
    m_title = makeLabel({}, "title");
    m_paper = new Segmented(nullptr, Segmented::Look::Quiet);
    m_paper->setObjectName(u"history.paper"_s);
    auto *head = new QHBoxLayout;
    head->addWidget(m_title, 1);
    head->addWidget(m_paper);

    m_preview = new ReceiptView;
    m_preview->setObjectName(u"history.preview"_s);
    auto *paper = new QWidget;
    auto *centered = new QVBoxLayout(paper);
    centered->setContentsMargins(0, 0, 0, 0);
    centered->addWidget(m_preview, 0, Qt::AlignHCenter | Qt::AlignTop);
    centered->addStretch();
    m_scroll = makeScroll(paper);
    m_nothing = makeLabel({}, "soft");
    m_nothing->setAlignment(Qt::AlignCenter);
    m_nothing->setWordWrap(true);

    m_voided = makePanel("white");
    m_voidedTitle = makeLabel({}, "strong");
    m_voidedTitle->setWordWrap(true);
    m_voidedText = makeLabel({});
    m_voidedText->setWordWrap(true);
    auto *voided = new QVBoxLayout(m_voided);
    voided->setContentsMargins(16, 12, 16, 12);
    voided->setSpacing(0);
    voided->addWidget(m_voidedTitle);
    voided->addWidget(m_voidedText);

    m_reprint = new Button({}, nullptr, Button::Kind::Main);
    m_reprint->setObjectName(u"history.reprint"_s);
    m_pdf = new Button({}, nullptr, Button::Kind::White);
    m_pdf->setObjectName(u"history.pdf"_s);
    m_return = new Button({}, nullptr, Button::Kind::White);
    m_return->setObjectName(u"history.return"_s);
    m_void = new Button({}, nullptr, Button::Kind::DangerWhite);
    m_void->setObjectName(u"history.void"_s);
    auto *actions = new QGridLayout;
    actions->setSpacing(8);
    for (auto *button : {m_reprint, m_pdf, m_return, m_void}) {
        button->setFixedHeight(46);
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    }
    actions->addWidget(m_reprint, 0, 0);
    actions->addWidget(m_pdf, 0, 1);
    actions->addWidget(m_return, 1, 0);
    actions->addWidget(m_void, 1, 1);
    actions->setColumnStretch(0, 1);
    actions->setColumnStretch(1, 1);

    auto *layout = new QVBoxLayout(sheet);
    layout->setContentsMargins(22, 18, 22, 20);
    layout->setSpacing(10);
    layout->addLayout(head);
    layout->addWidget(m_scroll, 1);
    layout->addWidget(m_nothing, 1);
    layout->addWidget(m_voided);
    layout->addLayout(actions);
    return sheet;
}

void HistoryScreen::refresh()
{
    m_day = Day::Today;
    {
        const QSignalBlocker quiet(m_search->edit());
        m_search->edit()->clear();
    }
    m_paper->setCurrent(m_context.settings().receipt().paperMm >= 80 ? 1 : 0);
    m_list->table()->select({});
    m_choice = {};
    fill();
    m_list->table()->setFocus();
}

void HistoryScreen::retranslate()
{
    Screen::retranslate();
    m_today->setLabel(tr("Hari ini"));
    m_yesterday->setLabel(tr("Kemarin"));
    m_search->edit()->setPlaceholderText(tr("Cari nomor struk atau nama barang"));
    m_search->edit()->setAccessibleName(tr("Cari nomor struk atau nama barang"));
    m_list->table()->setAccessibleName(tr("Daftar transaksi"));
    m_list->table()->setColumns({{tr("Jam"), 68},
                                 {tr("Nomor"), 76},
                                 {tr("Barang")},
                                 {tr("Cara bayar"), 112},
                                 {tr("Total"), 120, Qt::AlignRight},
                                 {tr("Status"), 134}});
    m_paper->setAccessibleName(tr("Lebar kertas"));
    m_paper->setOptions({tr("58 mm"), tr("80 mm")});
    m_nothing->setText(tr("Pilih transaksi untuk melihat struknya."));
    m_reprint->setLabel(tr("Cetak ulang"));
    m_pdf->setLabel(tr("Simpan PDF"));
    m_return->setLabel(tr("Retur barang"));
    m_void->setLabel(tr("Batalkan transaksi"));
    if (m_context.user)
        fill();
}

QDate HistoryScreen::date() const
{
    const auto today = m_context.clock().now().date();
    return m_day == Day::Today ? today : m_day == Day::Yesterday ? today.addDays(-1) : m_other;
}

void HistoryScreen::setDay(Day day)
{
    m_day = day;
    fill();
}

void HistoryScreen::pickDate()
{
    // jam komputer mungkin pernah terlalu maju
    const auto latest = std::max(m_context.clock().now().date(), m_context.sales().lastDay());
    if (const auto chosen = askDate(this, date(), latest)) {
        m_other = *chosen;
        setDay(Day::Other);
    } else {
        fill();
    }
}

void HistoryScreen::fill()
{
    m_today->setChecked(m_day == Day::Today);
    m_yesterday->setChecked(m_day == Day::Yesterday);
    m_pick->setChecked(m_day == Day::Other);
    m_pick->setLabel(m_day == Day::Other ? uiShortDate(m_other) : tr("Pilih tanggal"));

    const auto day = date().toString(Qt::ISODate);
    const auto text = m_search->edit()->text().simplified();
    QList<TableRow> rows;
    for (const auto &sale : m_context.sales().list(day, text)) {
        const auto badge = [](const QString &text, Token back, Token front) {
            return TableCell{text, TableCell::Look::Badge, theme::color(back), theme::color(front)};
        };
        const auto status = sale.voided ? badge(tr("Batal"), Token::Red, Token::White)
            : sale.returned > 0 ? badge(tr("Retur %1").arg(formatRupiah(sale.returned)), Token::Warn, Token::Ink)
            : sale.method == PayMethod::Debt ? badge(tr("Kasbon"), Token::Warn, Token::Ink)
                                             : badge(tr("Lunas"), Token::Good, Token::GoodText);
        rows << TableRow{sale.id,
                         {{uiTime(sale.at)},
                          {receiptNumber(sale.number), TableCell::Look::Strong},
                          {sale.items},
                          {payMethodText(sale.method)},
                          {formatRupiah(sale.total), sale.voided ? TableCell::Look::Struck : TableCell::Look::Strong},
                          status}};
    }
    if (text.isEmpty()) {
        m_list->setRows(rows, tr("Belum ada transaksi di tanggal ini"),
                        m_day == Day::Today ? tr("Transaksi yang selesai di layar Kasir muncul di sini.") : tr("Pilih tanggal lain di atas."));
    } else {
        m_list->setRows(rows, tr("Transaksi tidak ditemukan"), tr("Coba nomor atau nama barang lain, atau ganti tanggalnya."));
    }

    m_summary->setVisible(m_context.isOwner());
    if (m_context.isOwner()) {
        const auto summary = m_context.reports().summary({date(), date()});
        auto line = tr("%n transaksi", nullptr, summary.sales) + u", "_s + tr("omzet %1").arg(formatRupiah(summary.revenue, true));
        if (summary.voided > 0)
            line += u", "_s + tr("%n batal", nullptr, summary.voided);
        if (summary.returned > 0)
            line += u", "_s + tr("retur %1").arg(formatRupiah(summary.returned, true));
        if (const auto late = m_context.reports().lateReturns(date()); late.size() > 2) {
            line += u", "_s + tr("termasuk %n struk dari hari lain", nullptr, int(late.size()));
        } else if (!late.isEmpty()) {
            QStringList numbers;
            for (const auto &[number, soldOn] : late)
                numbers << receiptNumber(number, soldOn, date());
            line += u", "_s + tr("termasuk struk %1").arg(numbers.join(u", "_s));
        }
        m_summary->setText(line);
    }

    auto *table = m_list->table();
    if (!m_choice.restore(table, text) && !table->selected() && !rows.isEmpty())
        table->select(rows.first().id);
    showSale(table->selected());
}

void HistoryScreen::showSale(std::optional<qint64> id)
{
    m_receipt = id ? m_context.sales().receipt(*id) : std::nullopt;
    const bool shown = m_receipt.has_value();
    m_title->setText(shown ? tr("Struk %1").arg(receiptNumber(m_receipt->number)) : tr("Struk"));
    for (QWidget *part : {static_cast<QWidget *>(m_paper), static_cast<QWidget *>(m_scroll), static_cast<QWidget *>(m_reprint),
                          static_cast<QWidget *>(m_pdf)})
        part->setVisible(shown);
    m_nothing->setVisible(!shown);
    const auto lines = shown && !m_receipt->voidedAt ? m_context.returns().lines(*id) : QList<ReturnableLine>();
    m_return->setVisible(std::any_of(lines.begin(), lines.end(), [](const ReturnableLine &line) { return line.returnedQty < line.baseQty; }));
    m_void->setVisible(shown && !m_receipt->voidedAt && m_receipt->returns.isEmpty());
    m_voided->setVisible(shown && (m_receipt->voidedAt || !m_receipt->returns.isEmpty()));
    if (!shown)
        return;
    m_receipt->copy = !m_context.printer().isUnprinted(*id);
    m_preview->setReceipt(*m_receipt, paperMm());
    m_return->setLocked(!m_context.isOwner());
    m_void->setLocked(!m_context.isOwner());
    explain();
}

void HistoryScreen::explain()
{
    const auto time = [this](const QDateTime &at) {
        return at.date() == m_receipt->at.date() ? uiTime(at) : uiShortDate(at.date()) + u' ' + uiTime(at);
    };
    if (m_receipt->voidedAt) {
        const auto when = time(*m_receipt->voidedAt);
        const auto reason = m_receipt->voidReason == VoidReason::Other ? m_receipt->voidNote
                                                                       : voidReasonText(m_receipt->voidReason.value_or(VoidReason::Other));
        m_voidedTitle->setText(m_receipt->voidedBy == m_receipt->voidAllowedBy
                                   ? tr("Dibatalkan %1 oleh %2").arg(when, m_receipt->voidedBy)
                                   : tr("Dibatalkan %1 oleh %2, izin %3").arg(when, m_receipt->voidedBy, m_receipt->voidAllowedBy));
        m_voidedText->setText(tr("Alasan: %1. Stok sudah kembali.").arg(reason) + u' ' + moneyBackText(m_receipt->voidBack));
    } else if (!m_receipt->returns.isEmpty()) {
        const auto &last = m_receipt->returns.last();
        const auto who = last.by == last.allowedBy ? last.by : tr("%1, izin %2").arg(last.by, last.allowedBy);
        m_voidedTitle->setText(tr("Retur %1, %2 oleh %3").arg(formatRupiah(last.total, true), time(last.at), who));
        m_voidedText->setText(tr("Alasan: %1.").arg(last.reason == ReturnReason::Other ? last.note : returnReasonText(last.reason)) + u' '
                              + moneyBackText(last.given) + u' ' + errorText({ErrorCode::HasReturns}));
    }
}

int HistoryScreen::paperMm() const
{
    return m_paper->current() == 1 ? 80 : 58;
}

void HistoryScreen::reprint()
{
    if (!m_receipt)
        return;
    auto settings = m_context.settings().receipt();
    if (settings.printerName.isEmpty()) {
        toast(this, m_context.isOwner() ? tr("Printer belum dipilih. Pilih dulu lewat Pengaturan.")
                                        : tr("Printer belum dipilih. Minta Pemilik memilihnya lewat Pengaturan."));
        return;
    }
    settings.paperMm = paperMm();
    m_receipt->copy = !m_context.printer().isUnprinted(m_receipt->saleId);
    m_context.printer().print(*m_receipt, settings);
    ignoreSecondClick();
    toast(this, tr("Struk %1 dikirim ke printer.").arg(receiptNumber(m_receipt->number)));
}

void HistoryScreen::savePdf()
{
    if (!m_receipt)
        return;
    const auto number = receiptNumber(m_receipt->number);
    const auto path = m_choosePath(tr("Struk %1 %2.pdf").arg(m_receipt->at.date().toString(Qt::ISODate), number));
    if (path.isEmpty())
        return;
    const auto saved = saveReceiptPdf(*m_receipt, paperMm(), path);
    toast(this, saved.ok() ? tr("Struk %1 disimpan sebagai PDF.").arg(number) : errorText(saved.error()));
}

void HistoryScreen::returnGoods()
{
    if (!m_receipt)
        return;
    const auto number = receiptNumber(m_receipt->number);
    const auto refund = returnSaleDialog(this, m_context, *m_receipt);
    if (!refund)
        return;
    toast(this, tr("Retur dari %1 tersimpan.").arg(number) + u' ' + refundText(*refund, m_receipt->customer));
    fill();
    emit stockChanged();
}

void HistoryScreen::voidSale()
{
    if (!m_receipt)
        return;
    const auto refund = voidSaleDialog(this, m_context, *m_receipt);
    if (!refund)
        return;
    toast(this, tr("Transaksi %1 dibatalkan.").arg(receiptNumber(m_receipt->number)) + u' ' + refundText(*refund, m_receipt->customer));
    fill();
    emit stockChanged();
}

} // namespace ks
