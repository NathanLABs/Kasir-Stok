#include "app/screens/reports.h"

#include "app/charts/barchart.h"
#include "app/charts/methodbar.h"
#include "app/dialogs/google.h"
#include "app/dialogs/pickdate.h"
#include "app/export/exportbutton.h"
#include "app/google/googlesheets.h"
#include "app/language.h"
#include "app/reasons.h"
#include "app/ui/controls.h"
#include "app/ui/emptystate.h"
#include "app/ui/table.h"
#include "app/ui/theme.h"
#include "core/reporttables.h"

#include <QHBoxLayout>
#include <QPainter>
#include <QScrollArea>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

namespace {

enum Page { ChartPage, TablePage, EmptyPage };
constexpr int kTop = 10;

class SalesRow : public QWidget
{
public:
    SalesRow(const ItemSales &item, Rupiah highest)
        : m_name(item.name), m_qty(formatQty(item.qty) + u' ' + item.unit), m_amount(formatRupiah(item.revenue)), m_revenue(item.revenue), m_highest(highest)
    {
        setFixedHeight(54);
        setToolTip(item.name);
        setAccessibleName(m_name + u", "_s + m_qty + u", "_s + m_amount);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        const auto strong = theme::font(15, 600), plain = theme::font(14, 400), bold = theme::font(15, 700);
        const auto quantity = QFontMetrics(plain).elidedText(m_qty, Qt::ElideRight, width() * 3 / 10);
        const int amount = QFontMetrics(bold).horizontalAdvance(m_amount) + 2, qty = QFontMetrics(plain).horizontalAdvance(quantity) + 2;
        const auto name = QFontMetrics(strong).elidedText(m_name, Qt::ElideRight, width() - amount - qty - 20);
        const int nameWidth = QFontMetrics(strong).horizontalAdvance(name);
        p.setPen(theme::color(Token::Ink));
        p.setFont(strong);
        p.drawText(QRect(0, 4, nameWidth + 2, 24), Qt::AlignLeft | Qt::AlignVCenter, name);
        p.setFont(bold);
        p.drawText(QRect(width() - amount, 4, amount, 24), Qt::AlignRight | Qt::AlignVCenter, m_amount);
        p.setPen(theme::color(Token::Soft));
        p.setFont(plain);
        p.drawText(QRect(nameWidth + 8, 4, qty, 24), Qt::AlignLeft | Qt::AlignVCenter, quantity);
        if (m_revenue <= 0 || m_highest <= 0)
            return;
        p.setPen(Qt::NoPen);
        p.setBrush(theme::color(Token::PayCash));
        p.drawRoundedRect(QRect(0, 32, qMax(6, int(width() * m_revenue / m_highest)), 10), 4, 4);
    }

private:
    const QString m_name, m_qty, m_amount;
    const Rupiah m_revenue, m_highest;
};

} // namespace

ReportsScreen::ReportsScreen(AppContext &context, QWidget *parent) : Screen(parent), m_context(context)
{
    auto *presets = new QHBoxLayout;
    presets->setSpacing(8);
    const std::pair<Preset, const char *> names[] = {{Preset::Today, "report.today"}, {Preset::Week, "report.week"}, {Preset::Month30, "report.month30"},
                                                     {Preset::ThisMonth, "report.thisMonth"}, {Preset::Picked, "report.pick"}};
    for (const auto &[preset, name] : names) {
        auto *button = new Button({}, this, Button::Kind::Chip);
        button->setObjectName(QString::fromLatin1(name));
        button->setCheckable(true);
        presets->addWidget(button);
        m_presets << std::pair(preset, button);
        connect(button, &QPushButton::clicked, this, [this, preset] {
            if (preset == Preset::Picked)
                pickRange();
            else
                choose(preset);
        });
    }
    presets->addStretch();
    m_export = new ExportButton(m_context.exporter(), [this] {
        const auto from = m_range.from.toString(Qt::ISODate), to = m_range.to.toString(Qt::ISODate);
        return ExportButton::Content{tr("Laporan %1").arg(uiRange(m_range.from, m_range.to)), tr("Laporan"), from == to ? to : tr("%1 sampai %2").arg(from, to),
                                     reportTables(m_context.reports(), m_range, m_context.settings().shop())};
    }, this);
    m_export->setObjectName(u"report.export"_s);
    if (m_context.google().isAvailable())
        m_export->setGoogle([this](const ExportButton::Content &report) { sendToGoogle(this, m_context, report.title, report.tables); });
    presets->addWidget(m_export);

    auto *figures = new QHBoxLayout;
    figures->setSpacing(14);
    figures->setContentsMargins(4, 0, 4, 0);
    const char *values[] = {"report.revenue", "report.profit", "report.sales", "report.average"};
    for (size_t i = 0; i < m_figures.size(); ++i) {
        auto &figure = m_figures[i];
        figure = {makeLabel({}, "strong"), new FitLabel(i == 0 ? 44 : 25, 800), makeLabel({}, "note")};
        figure.value->setObjectName(QString::fromLatin1(values[i]));
        auto *column = new QVBoxLayout;
        column->setSpacing(0);
        column->addStretch();
        column->addWidget(figure.name);
        column->addWidget(figure.value);
        column->addWidget(figure.note);
        figures->addLayout(column, i == 0 ? 9 : i == 2 ? 4 : 7);
    }

    auto *left = new QVBoxLayout;
    left->setContentsMargins(20, 18, 20, 18);
    left->setSpacing(14);
    left->addLayout(presets);
    left->addLayout(figures);
    left->addWidget(buildChart(), 1);
    left->addWidget(buildMethods());
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(left, 1);
    layout->addWidget(buildTop());
    ReportsScreen::retranslate();
}

QWidget *ReportsScreen::buildChart()
{
    auto *panel = makePanel("white", this);
    m_chartTitle = makeLabel({}, "heading");
    m_view = new Segmented(nullptr, Segmented::Look::Quiet);
    m_view->setObjectName(u"report.view"_s);
    m_view->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    m_chart = new BarChart;
    m_chart->setObjectName(u"report.chart"_s);
    m_table = new DataTable;
    m_table->setObjectName(u"report.table"_s);
    m_nothing = new EmptyState;
    m_pages = new QStackedWidget;
    m_pages->addWidget(m_chart);
    m_pages->addWidget(m_table);
    m_pages->addWidget(m_nothing);
    auto *head = new QHBoxLayout;
    head->addWidget(m_chartTitle);
    head->addStretch();
    head->addWidget(m_view);
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(18, 12, 18, 12);
    layout->setSpacing(6);
    layout->addLayout(head);
    layout->addWidget(m_pages, 1);
    connect(m_view, &Segmented::changed, this, [this] { fillPoints(); });
    return panel;
}

QWidget *ReportsScreen::buildMethods()
{
    auto *panel = makePanel("white", this);
    panel->setObjectName(u"report.methods"_s);
    m_methodsTitle = makeLabel({}, "heading");
    m_methodBar = new MethodBar;
    auto *columns = new QHBoxLayout;
    columns->setSpacing(14);
    for (size_t i = 0; i < m_methods.size(); ++i) {
        auto &method = m_methods[i];
        method = {makeLabel({}, "strong"), new FitLabel(20, 700), makeLabel({}, "note")};
        method.share->setWordWrap(true);
        auto *mark = new QFrame;
        mark->setFixedSize(12, 12);
        mark->setStyleSheet(u"background: %1; border-radius: 4px"_s.arg(MethodBar::colorOf(PayMethod(i)).name()));
        auto *name = new QHBoxLayout;
        name->setSpacing(8);
        name->addWidget(mark);
        name->addWidget(method.name, 1);
        auto *column = new QVBoxLayout;
        column->setSpacing(0);
        column->addLayout(name);
        column->addWidget(method.amount);
        column->addWidget(method.share);
        column->addStretch();
        columns->addLayout(column, i == 3 ? 5 : 4);
    }
    auto *layout = new QVBoxLayout(panel);
    layout->setContentsMargins(18, 12, 18, 12);
    layout->setSpacing(8);
    layout->addWidget(m_methodsTitle);
    layout->addWidget(m_methodBar);
    layout->addLayout(columns);
    return panel;
}

QWidget *ReportsScreen::buildTop()
{
    auto *sheet = makePanel("sheet", this);
    sheet->setFixedWidth(400);
    m_topTitle = makeLabel({}, "title");
    m_topNote = makeLabel({}, "soft");
    m_top = makeScroll();
    auto *head = new QHBoxLayout;
    head->addWidget(m_topTitle);
    head->addStretch();
    head->addWidget(m_topNote);
    auto *layout = new QVBoxLayout(sheet);
    layout->setContentsMargins(22, 24, 22, 12);
    layout->setSpacing(12);
    layout->addLayout(head);
    layout->addWidget(m_top, 1);
    return sheet;
}

void ReportsScreen::retranslate()
{
    Screen::retranslate();
    const QString presets[] = {tr("Hari ini"), tr("7 hari"), tr("30 hari"), tr("Bulan ini"), tr("Pilih tanggal")};
    for (int i = 0; i < m_presets.size(); ++i)
        m_presets[i].second->setLabel(presets[i]);
    m_export->retranslate();
    const QString figures[] = {tr("Omzet"), tr("Laba kotor"), tr("Transaksi"), tr("Rata-rata belanja")};
    for (size_t i = 0; i < m_figures.size(); ++i)
        m_figures[i].name->setText(figures[i]);
    m_view->setAccessibleName(tr("Cara menampilkan omzet"));
    m_view->setOptions({tr("Grafik"), tr("Tabel")});
    m_table->setColumns({{tr("Tanggal")}, {tr("Transaksi"), 100, Qt::AlignRight}, {tr("Omzet"), 140, Qt::AlignRight}, {tr("Laba kotor"), 140, Qt::AlignRight}});
    m_nothing->setContent(tr("Belum ada penjualan di tanggal ini"), tr("Pilih tanggal lain, atau mulai jualan dari menu Kasir."));
    m_methodsTitle->setText(tr("Cara bayar"));
    for (size_t i = 0; i < m_methods.size(); ++i)
        m_methods[i].name->setText(payMethodText(PayMethod(i)));
    m_topTitle->setText(tr("Barang terlaris"));
    m_topNote->setText(tr("menurut omzet"));
    if (m_context.isOwner())
        fill();
}

DateRange ReportsScreen::rangeOf(Preset preset) const
{
    const auto today = m_context.clock().now().date();
    switch (preset) {
    case Preset::Today: return {today, today};
    case Preset::Week: return {today.addDays(-6), today};
    case Preset::Month30: return {today.addDays(-29), today};
    case Preset::ThisMonth: return {QDate(today.year(), today.month(), 1), today};
    case Preset::Picked: return m_picked;
    }
    return {today, today};
}

void ReportsScreen::refresh()
{
    choose(m_preset);
}

void ReportsScreen::choose(Preset preset)
{
    m_preset = preset;
    m_range = rangeOf(preset);
    for (const auto &[other, button] : m_presets)
        button->setChecked(other == preset);
    fill();
}

void ReportsScreen::pickRange()
{
    choose(m_preset); // hanya satu tombol yang boleh menyala
    const auto latest = qMax(m_context.clock().now().date(), m_context.reports().lastDay());
    const auto picked = askRange(this, m_range, latest);
    if (picked)
        m_picked = *picked;
    choose(picked ? Preset::Picked : m_preset);
}

void ReportsScreen::fill()
{
    const auto summary = m_context.reports().summary(m_range);
    m_figures[0].value->setText(formatRupiah(summary.revenue, true));
    m_figures[0].note->setText(uiRange(m_range.from, m_range.to));
    m_figures[1].value->setText(formatRupiah(summary.profit, true));
    const auto share = summary.profitPermille();
    m_figures[1].note->setText(share ? tr("%1% dari omzet").arg(formatQty(*share * 100)) : QString());
    m_figures[2].value->setText(formatRupiah(summary.sales));
    m_figures[2].note->setText(summary.voided > 0 ? tr("tanpa %n yang batal", nullptr, summary.voided) : tr("tidak ada yang batal"));
    m_figures[3].value->setText(formatRupiah(summary.average(), true));
    m_figures[3].note->setText(tr("per transaksi"));
    m_view->setVisible(summary.sales > 0 || summary.returned > 0);
    fillPoints();
    fillMethods(summary.revenue);
    fillTop();
}

void ReportsScreen::fillPoints()
{
    const bool monthly = m_range.monthly();
    m_chartTitle->setText(monthly ? tr("Omzet per bulan") : tr("Omzet per hari"));
    m_chart->setAccessibleName(m_chartTitle->text());
    m_table->setAccessibleName(m_chartTitle->text());
    const auto today = m_context.clock().now().date();
    const auto points = m_context.reports().points(m_range);
    QList<Bar> bars;
    QList<TableRow> rows;
    ReportPoint sum;
    for (const auto &point : points) {
        const auto full = uiFormat(point.start, monthly ? u"MMMM yyyy"_s : u"dddd, d MMMM yyyy"_s);
        const auto label = monthly ? uiFormat(point.start, m_range.from.year() == m_range.to.year() ? u"MMM"_s : u"MMM yy"_s)
                         : point.start == today ? tr("Hari ini")
                         : uiFormat(point.start, points.size() <= 7 ? u"ddd d"_s : u"d MMM"_s);
        const auto sales = tr("%n transaksi", nullptr, point.sales);
        bars << Bar{label, full, point.revenue, tr("%1, laba kotor %2").arg(sales, formatRupiah(point.profit))};
        rows << TableRow{point.start.toJulianDay(), {{full}, {formatRupiah(point.sales)}, {formatRupiah(point.revenue), TableCell::Look::Strong}, {formatRupiah(point.profit)}}};
        sum.sales += point.sales;
        sum.revenue += point.revenue;
        sum.profit += point.profit;
    }
    const auto strong = TableCell::Look::Strong;
    rows << TableRow{0, {{tr("Jumlah"), strong}, {formatRupiah(sum.sales), strong}, {formatRupiah(sum.revenue), strong}, {formatRupiah(sum.profit), strong}}};
    m_chart->setBars(bars);
    m_table->setRows(rows);
    m_pages->setCurrentIndex(m_view->isHidden() ? EmptyPage : m_view->current() == 0 ? ChartPage : TablePage);
}

void ReportsScreen::fillMethods(Rupiah revenue)
{
    const auto amounts = m_context.reports().methods(m_range);
    m_methodBar->setAmounts(amounts);
    const bool shares = revenue > 0 && std::none_of(amounts.begin(), amounts.end(), [](Rupiah amount) { return amount < 0; });
    for (size_t i = 0; i < m_methods.size(); ++i) {
        m_methods[i].amount->setText(formatRupiah(amounts[i]));
        auto share = shares ? QString::number((amounts[i] * 200 + revenue) / (2 * revenue)) + u'%' : QString();
        if (PayMethod(i) == PayMethod::Debt && amounts[i] != 0)
            share += (share.isEmpty() ? QString() : u", "_s) + tr("dibayar belakangan");
        m_methods[i].share->setText(share);
    }
}

void ReportsScreen::fillTop()
{
    auto *list = new QWidget;
    list->setObjectName(u"report.top"_s);
    auto *rows = new QVBoxLayout(list);
    rows->setContentsMargins(0, 0, 8, 0);
    rows->setSpacing(4);
    const auto items = m_context.reports().items(m_range, kTop);
    for (const auto &item : items)
        rows->addWidget(new SalesRow(item, items.first().revenue));
    if (items.isEmpty())
        rows->addWidget(makeLabel(tr("Belum ada barang yang terjual."), "soft"));
    rows->addStretch();
    setScrollContent(m_top, list);
}

} // namespace ks
