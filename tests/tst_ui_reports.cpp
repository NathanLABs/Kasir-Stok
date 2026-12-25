#include "app/charts/barchart.h"
#include "app/charts/methodbar.h"
#include "app/screens/reports.h"
#include "app/ui/rail.h"
#include "app/ui/table.h"
#include "paintrecorder.h"
#include "till.h"

#include <QCalendarWidget>
#include <QPainter>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

struct Office : Till
{
    explicit Office(bool day = true) : Till(true)
    {
        if (day)
            shop.sampleDay();
        window.go(Page::Reports);
    }
    QString text(const char *name) { return get<QLabel>(name)->text(); }
    void click(const char *name) { clickOn(get<Button>(name)); }
    bool says(const QString &text) const { return visibleTexts(window.findChild<ReportsScreen *>()).join(u'\n').contains(text); }
    BarChart *chart() { return get<BarChart>("report.chart"); }
    DataTable *table() { return get<DataTable>("report.table"); }
    void pick(const QDate &from, const QDate &to)
    {
        whenDialog([=](Dialog *dialog) {
            find<QCalendarWidget>(dialog, u"date.from"_s)->setSelectedDate(from);
            find<QCalendarWidget>(dialog, u"date.to"_s)->setSelectedDate(to);
            clickOn(find<Button>(dialog, u"date.show"_s));
        });
        click("report.pick");
    }
    QStringList top()
    {
        QStringList list;
        for (const auto *row : get<QWidget>("report.top")->findChildren<QWidget *>(Qt::FindDirectChildrenOnly)) {
            if (!row->accessibleName().isEmpty())
                list << row->accessibleName();
        }
        return list;
    }
};

} // namespace

class TstUiReports : public QObject
{
    Q_OBJECT
private slots:
    void angkanya()
    {
        Office office;
        QCOMPARE(office.text("report.revenue"), u"Rp562.000"_s);
        QCOMPARE(office.text("report.profit"), u"Rp61.950"_s);
        QVERIFY(office.says(u"11% dari omzet"_s));
        QCOMPARE(office.text("report.sales"), u"5"_s);
        QVERIFY(office.says(u"tanpa 1 yang batal"_s));
        QCOMPARE(office.text("report.average"), u"Rp112.400"_s);
        QVERIFY(office.says(u"17 sampai 23 Desember 2026"_s));
        QVERIFY(office.says(u"Omzet per hari"_s));
    }

    void rentang()
    {
        Office office;
        office.click("report.today");
        QVERIFY(office.says(u"23 Desember 2026"_s) && !office.says(u"sampai"_s));
        office.click("report.month30");
        QVERIFY(office.says(u"24 Nov sampai 23 Des 2026"_s));
        office.click("report.thisMonth");
        QVERIFY(office.says(u"1 sampai 23 Desember 2026"_s));
        office.pick({2026, 12, 22}, {2026, 12, 20});
        QVERIFY(office.says(u"20 sampai 22 Desember 2026"_s));
        QCOMPARE(office.text("report.revenue"), u"Rp0"_s);
        QVERIFY(office.get<Button>("report.pick")->isChecked());
        whenDialog([](Dialog *dialog) {
            QCOMPARE(find<QCalendarWidget>(dialog, u"date.from"_s)->selectedDate(), QDate(2026, 12, 20));
            QCOMPARE(find<QCalendarWidget>(dialog, u"date.to"_s)->maximumDate(), QDate(2026, 12, 23));
            dialog->reject();
        });
        office.click("report.pick");
        QVERIFY(office.says(u"20 sampai 22 Desember 2026"_s));
        office.pick({2025, 12, 1}, {2026, 1, 31});
        QVERIFY(office.says(u"1 Des 2025 sampai 31 Jan 2026"_s));
    }

    void batalMemilih_pilihannyaTetap()
    {
        Office office;
        whenDialog([&office](Dialog *dialog) {
            QVERIFY(!office.get<Button>("report.pick")->isChecked());
            dialog->reject();
        });
        office.click("report.pick");
        QVERIFY(office.get<Button>("report.week")->isChecked());
        QVERIFY(!office.get<Button>("report.pick")->isChecked());
    }

    void tabelSamaDenganGrafik()
    {
        Office office;
        clickOn(office.get<Segmented>("report.view")->button(1));
        QVERIFY(!office.chart()->isVisible());
        auto *table = office.table();
        QVERIFY(table->isVisible());
        QCOMPARE(table->rowCount(), 8);
        QCOMPARE(table->textAt(0, 0), u"Kamis, 17 Desember 2026"_s);
        QCOMPARE(table->textAt(0, 2), u"0"_s);
        QCOMPARE(table->textAt(6, 1), u"5"_s);
        QCOMPARE(table->textAt(6, 2), u"562.000"_s);
        QCOMPARE(table->textAt(6, 3), u"61.950"_s);
        QCOMPARE(table->textAt(7, 0), u"Jumlah"_s);
        QCOMPARE(table->textAt(7, 2), u"562.000"_s);
        office.window.go(Page::Cashier);
        office.window.go(Page::Reports);
        QVERIFY(office.table()->isVisible());
    }

    void lebihDariSebulan_perBulan()
    {
        Office office;
        office.pick({2026, 10, 5}, {2026, 12, 23});
        QVERIFY(office.says(u"Omzet per bulan"_s));
        clickOn(office.get<Segmented>("report.view")->button(1));
        QCOMPARE(office.table()->rowCount(), 4);
        QCOMPARE(office.table()->textAt(0, 0), u"Oktober 2026"_s);
        QCOMPARE(office.table()->textAt(2, 2), u"562.000"_s);
    }

    void omzetMinus()
    {
        Office office(false);
        const auto sale = office.shop.sampleDay(SampleDay::WithoutReturn).dus;
        office.shop.clock->t = office.shop.clock->t.addDays(1);
        const auto line = office.shop.context->returns().lines(sale).first().saleLineId;
        QVERIFY(office.shop.context->returns().save({sale, {{line, 5000}}, ReturnReason::WrongItem}, {office.shop.owner().id}).ok());
        office.window.go(Page::Reports);
        office.click("report.today");
        QCOMPARE(office.text("report.revenue"), formatRupiah(-16'000, true));
        QCOMPARE(office.text("report.sales"), u"0"_s);
        QVERIFY(!office.says(u"%"_s));
        QCOMPARE(office.chart()->barRect(0).height() > 0, true);
        office.click("report.week");
        const auto before = office.chart()->barRect(5), after = office.chart()->barRect(6);
        QVERIFY(before.bottom() <= after.top() + 1);
        QVERIFY(after.bottom() <= office.chart()->height());
    }

    void angkaDiBatang_tidakMenimpaYangLain()
    {
        BarChart chart;
        chart.resize(620, 230);
        QList<Bar> bars;
        for (int i = 0; i < 30; ++i)
            bars << Bar{u"%1 Des"_s.arg(i), {}, i == 20 ? 1'455'000 : i == 27 ? 950'000 : 800'000 + i * 1000, {}};
        chart.setBars(bars);
        PaintRecorder recorder;
        QPainter painter(&recorder);
        chart.render(&painter, {}, {}, QWidget::DrawChildren);
        painter.end();
        QStringList texts;
        for (const auto &drawn : recorder.drawing.texts)
            texts << drawn.text;
        QVERIFY(texts.contains(u"1.455.000"_s));
        QVERIFY(!texts.contains(u"829.000"_s));
        QVERIFY(texts.contains(u"29 Des"_s));
    }

    void sumbu()
    {
        QCOMPARE(BarChart::ticks(0, 1'538'500), (QList<Rupiah>{0, 500'000, 1'000'000, 1'500'000}));
        QCOMPARE(BarChart::ticks(0, 0), QList<Rupiah>{0});
        QCOMPARE(BarChart::ticks(-16'000, 578'000), (QList<Rupiah>{-200'000, 0, 200'000, 400'000}));
        QCOMPARE(BarChart::ticks(-16'000, 0), (QList<Rupiah>{-20'000, -15'000, -10'000, -5'000, 0}));
        QCOMPARE(BarChart::ticks(0, 3), (QList<Rupiah>{0, 1, 2, 3}));
        for (const Rupiah highest : QList<Rupiah>{1, 7, 40, 999, 1'000'001, 123'456'789, 999'999'999'999}) {
            const auto ticks = BarChart::ticks(0, highest);
            QVERIFY(ticks.size() >= 2 && ticks.size() <= 5);
            QVERIFY(ticks.last() <= highest);
        }
    }

    void uangSingkat_data()
    {
        QTest::addColumn<Rupiah>("amount");
        QTest::addColumn<QString>("indonesian");
        QTest::addColumn<QString>("english");
        const auto row = [](Rupiah amount, const char *id, const char *en) { QTest::newRow(id) << amount << QString::fromUtf8(id) << QString::fromUtf8(en); };
        row(0, "0", "0");
        row(750, "750", "750");
        row(500'000, "500 rb", "500K");
        row(1'000'000, "1 jt", "1M");
        row(1'500'000, "1,5 jt", "1,5M");
        row(1'200'000'000, "1,2 M", "1,2B");
        row(-200'000, "\u2212200 rb", "\u2212200K");
        row(999'999, "1 jt", "1M");
    }

    void uangSingkat()
    {
        QFETCH(Rupiah, amount);
        QTEST(uiShortMoney(amount), "indonesian");
        LanguageManager language;
        language.set(u"en"_s);
        QTEST(uiShortMoney(amount), "english");
        language.set(u"id"_s);
    }

    void caraBayar()
    {
        Office office;
        const auto texts = visibleTexts(office.get<QWidget>("report.methods"));
        for (const auto &text : {u"Tunai"_s, u"274.000"_s, u"49%"_s, u"34.000"_s, u"6%"_s, u"194.000"_s, u"35%"_s, u"60.000"_s, u"11%, dibayar belakangan"_s})
            QVERIFY2(texts.contains(text), qPrintable(text));
    }

    void caraBayar_minusTanpaPersen()
    {
        Office office(false);
        const auto day = office.shop.sampleDay(SampleDay::WithoutReturn);
        office.shop.clock->t = office.shop.clock->t.addDays(1);
        const auto line = office.shop.context->returns().lines(day.dus).first().saleLineId;
        QVERIFY(office.shop.context->returns().save({day.dus, {{line, 5000}}, ReturnReason::WrongItem}, {office.shop.owner().id}).ok());
        Cart cart = Cart::fresh();
        cart.lines << CartLine{office.shop.id("mi"), office.shop.item("mi").base().id, 10'000};
        QVERIFY(office.shop.context->sales().finalize(cart, {PayMethod::Qris, 35'000}, {35'000}, {office.shop.cashier().id}).ok());
        office.window.go(Page::Reports);
        office.click("report.today");
        QCOMPARE(office.text("report.revenue"), u"Rp19.000"_s);
        const auto texts = visibleTexts(office.get<QWidget>("report.methods"));
        QVERIFY(texts.contains(formatRupiah(-16'000)) && texts.contains(u"35.000"_s));
        QVERIFY(!texts.join(u' ').contains(u'%'));
    }

    void barangTerlaris()
    {
        Office office;
        const auto top = office.top();
        QCOMPARE(top.value(0), u"Beras ramos, 17 kg, 254.528"_s);
        QCOMPARE(top.value(1), u"Mi goreng instan, 40 pcs, 129.224"_s);
        QCOMPARE(top.value(2), u"Minyak goreng 1 L, 4 pcs, 87.653"_s);
        QVERIFY(top.size() <= 10);
    }

    void barangTerlaris_sepuluhTeratas()
    {
        Office office;
        Cart cart = Cart::fresh();
        for (const auto &item : office.shop.context->catalog().search({}, {})) {
            if (item.stockQty >= 1000)
                cart.lines << CartLine{item.id, item.base().id, 1000};
        }
        const auto total = office.shop.context->sales().price(cart).total;
        QVERIFY(office.shop.context->sales().finalize(cart, {PayMethod::Cash, total}, {total}, {office.shop.cashier().id}).ok());
        office.window.go(Page::Reports);
        QCOMPARE(office.top().size(), 10);
    }

    void sorot()
    {
        Office office;
        auto *chart = office.chart();
        const auto spot = chart->barRect(6).center();
        QTest::mouseMove(chart, spot);
        QCOMPARE(chart->highlighted(), 6);
        QCOMPARE(chart->accessibleDescription(), u"Rabu, 23 Desember 2026, Rp562.000, 5 transaksi, laba kotor 61.950"_s);
        chart->setFocus(Qt::TabFocusReason);
        QTest::keyClick(chart, Qt::Key_Left);
        QCOMPARE(chart->highlighted(), 5);
        for (int i = 0; i < 9; ++i)
            QTest::keyClick(chart, Qt::Key_Left);
        QCOMPARE(chart->highlighted(), 0);
        QTest::keyClick(chart, Qt::Key_End);
        QCOMPARE(chart->highlighted(), 6);
        office.get<Button>("report.today")->setFocus();
        QCOMPARE(chart->highlighted(), -1);
    }

    void kosong()
    {
        Office office(false);
        QVERIFY(office.says(u"Belum ada penjualan di tanggal ini"_s));
        QVERIFY(!office.chart()->isVisible());
        QCOMPARE(office.text("report.average"), u"Rp0"_s);
        QVERIFY(office.top().isEmpty());
        QVERIFY(office.says(u"Belum ada barang yang terjual."_s));
    }

    void kasir_tidakBisaMembuka()
    {
        Till till;
        till.window.go(Page::Reports);
        QCOMPARE(till.window.current(), Page::Cashier);
        QVERIFY(!till.window.findChild<Rail *>()->labels().contains(u"Laporan"_s));
    }

    void lewatTengahMalam()
    {
        Office office;
        office.click("report.today");
        QCOMPARE(office.text("report.revenue"), u"Rp562.000"_s);
        office.shop.clock->t = office.shop.clock->t.addDays(1);
        office.window.go(Page::History);
        office.window.go(Page::Reports);
        QVERIFY(office.says(u"24 Desember 2026"_s));
        QCOMPARE(office.text("report.revenue"), u"Rp0"_s);
    }

    void bahasaDiganti()
    {
        Office office;
        LanguageManager language;
        language.set(u"en"_s);
        QVERIFY(office.says(u"17 to 23 December 2026"_s));
        QVERIFY(office.says(u"Revenue per day"_s));
        QCOMPARE(office.top().value(0), u"Beras ramos, 17 kg, 254.528"_s);
        language.set(u"id"_s);
    }
};

KS_UI_TEST_MAIN(TstUiReports)
#include "tst_ui_reports.moc"
