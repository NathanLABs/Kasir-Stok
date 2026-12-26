#include "app/mainwindow.h"
#include "app/receipt/shiftslip.h"
#include "app/screens/shiftscreen.h"
#include "app/ui/table.h"
#include "uisupport.h"

#include <QCheckBox>
#include <QTimer>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

struct Counter
{
    explicit Counter(bool drawerOpen = true) : shop(UiShop::Fill::Items, drawerOpen), window(*shop.context)
    {
        (void)shop.context->settings().setReceipt({u"POS-58"_s, 58, true});
        window.resize(1366, 688);
        window.show();
        if (!QTest::qWaitForWindowActive(&window))
            qFatal("Jendela tidak aktif");
    }
    void enter(bool owner = false) { window.enter(owner ? shop.owner() : shop.cashier()); }
    void openRegister(bool owner = false)
    {
        enter(owner);
        window.go(Page::Shift);
    }
    ShiftService &shifts() { return shop.context->shifts(); }
    void sell(const char *key, Milli qty)
    {
        const auto item = shop.item(key);
        Cart cart = Cart::fresh();
        cart.lines << CartLine{item.id, item.base().id, qty};
        const auto total = shop.context->sales().price(cart).total;
        QVERIFY(shop.context->sales().finalize(cart, {PayMethod::Cash, total}, {total}, {shop.cashier().id}).ok());
    }
    template <class T>
    T *get(const char *name) { return find<T>(&window, QString::fromLatin1(name)); }
    void click(const char *name) { clickOn(get<Button>(name)); }
    void count(const QString &amount)
    {
        typeInto(get<MoneyEdit>("shift.counted"), amount);
        click("shift.check");
    }
    bool says(const QString &text) const { return visibleTexts(&window).join(u'\n').contains(text); }

    UiShop shop;
    MainWindow window;
};

QString popup(const std::function<void()> &action)
{
    QString title;
    QTimer timer;
    QObject::connect(&timer, &QTimer::timeout, &timer, [&title] {
        if (auto *dialog = qobject_cast<Dialog *>(QApplication::activeModalWidget())) {
            title = dialog->windowTitle();
            dialog->reject();
        }
    });
    timer.start(5);
    action();
    QTest::qWait(60);
    return title;
}

} // namespace

class TstUiShift : public QObject
{
    Q_OBJECT
private slots:
    void modalAwal_ditanyaSekali()
    {
        Counter c(false);
        whenDialog([](Dialog *dialog) {
            QCOMPARE(dialog->windowTitle(), u"Buka kasir"_s);
            typeInto(find<MoneyEdit>(dialog, u"open.cash"_s), u"200000"_s);
            clickOn(find<Button>(dialog, u"open.confirm"_s));
        });
        c.enter();
        QTRY_VERIFY(c.shifts().current());
        QCOMPARE(c.shifts().current()->opening, 200'000);
        QCOMPARE(c.shifts().current()->openedBy, u"Rina"_s);
        QCOMPARE(popup([&] {
            c.window.lock();
            c.enter(true);
        }), QString());
    }

    void dilewati_tetapJualan()
    {
        Counter c(false);
        QCOMPARE(popup([&] { c.enter(); }), u"Buka kasir"_s);
        c.sell("mi", 1000);
        QCOMPARE(popup([&] {
            c.window.go(Page::History);
            c.window.go(Page::Cashier);
            c.window.lock();
            c.enter(true);
        }), QString());
        c.shop.clock->t = c.shop.clock->t.addDays(1);
        QCOMPARE(popup([&] { c.enter(); }), u"Buka kasir"_s);
        QVERIFY(!c.shifts().current());
    }

    void terkunciSelagiDitanya_ditanyaLagi()
    {
        Counter c(false);
        c.window.setIdleLimit(60);
        c.enter(true);
        QTRY_VERIFY(!c.shop.context->user);
        QCOMPARE(popup([&] { c.enter(); }), u"Buka kasir"_s);
    }

    void enterDuaKali_modalKosongDitolak()
    {
        Counter c(false);
        whenDialog([&c](Dialog *dialog) {
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
            QVERIFY(dialog->isVisible());
            QCOMPARE(dialog->error(), u"Jumlah uangnya belum diisi."_s);
            QVERIFY(!c.shifts().current());
            QTest::keyClicks(QApplication::focusWidget(), u"0"_s);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        });
        c.enter();
        QTRY_VERIFY(c.shifts().current());
        QCOMPARE(c.shifts().current()->opening, 0);
    }

    void dimatikan_tetapBisaDibuka()
    {
        Counter c(false);
        auto settings = c.shop.context->settings().cashier();
        settings.askOpening = false;
        QVERIFY(c.shop.context->settings().setCashier(settings).ok());
        QCOMPARE(popup([&] { c.enter(); }), QString());
        c.window.go(Page::Shift);
        QVERIFY(c.says(u"Kasir belum dibuka"_s));
        QVERIFY(!c.get<Button>("shift.close")->isVisible());
        whenDialog([](Dialog *dialog) {
            typeInto(find<MoneyEdit>(dialog, u"open.cash"_s), u"150000"_s);
            clickOn(find<Button>(dialog, u"open.confirm"_s));
        });
        c.click("shift.open");
        QCOMPARE(c.shifts().current()->opening, 150'000);
        QVERIFY(c.says(u"modal awal 150.000"_s));
        QVERIFY(c.get<Button>("shift.close")->isVisible());
    }

    void tokoTanpaBarang_belumDitanya()
    {
        UiShop shop(UiShop::Fill::People, false);
        MainWindow window(*shop.context);
        window.resize(1366, 688);
        window.show();
        QCOMPARE(popup([&] { window.enter(shop.owner()); }), QString());
    }

    void kemarinBelumDitutup()
    {
        Counter c;
        c.shop.clock->t = c.shop.clock->t.addDays(1);
        whenDialog([](Dialog *dialog) {
            QCOMPARE(dialog->windowTitle(), u"Kasir belum ditutup"_s);
            QVERIFY(visibleTexts(dialog).join(u' ').contains(u"23 Des"_s));
            clickOn(find<Button>(dialog, u"dialog.action"_s));
        });
        c.enter();
        QTRY_COMPARE(c.window.current(), Page::Shift);
        QCOMPARE(popup([&] { c.window.go(Page::Cashier); }), QString());
        QCOMPARE(popup([&] {
            c.window.lock();
            c.enter(true);
        }), u"Kasir belum ditutup"_s);
        QCOMPARE(c.window.current(), Page::Cashier);
        QCOMPARE(popup([&] {
            c.window.go(Page::History);
            c.window.go(Page::Cashier);
        }), QString());
    }

    void seharusnya_tersembunyi()
    {
        Counter c;
        c.shop.sampleDay();
        for (const bool owner : {false, true}) {
            c.openRegister(owner);
            QVERIFY(!c.get<QLabel>("shift.expected")->isVisible());
            QVERIFY(!c.says(u"479.000"_s));
            QVERIFY(!c.says(u"324.500"_s));
            QVERIFY(!c.get<Button>("shift.close")->isEnabled());
        }
        QCOMPARE(c.shifts().current()->counts, 0);
    }

    void tutup_kurangSeribu()
    {
        Counter c;
        c.shop.sampleDay();
        c.openRegister();
        c.count(u"478000"_s);
        QCOMPARE(c.get<QLabel>("shift.expected")->text(), u"479.000"_s);
        QVERIFY(c.says(u"Kurang"_s));
        QCOMPARE(c.get<QLabel>("shift.difference")->text(), u"1.000"_s);
        typeInto(c.get<QLineEdit>("shift.note"), u"Salah kembalian"_s);
        c.click("shift.close");
        QVERIFY(!c.shifts().current());
        const auto closed = c.shifts().closed(1).value(0);
        QCOMPARE(closed.counted, 478'000);
        QCOMPARE(closed.expected, 479'000);
        QCOMPARE(closed.note, u"Salah kembalian"_s);
        QCOMPARE(toastText(&c.window), u"Kasir ditutup. Kurang Rp1.000."_s);
        QTRY_COMPARE(c.shop.slips.size(), 1);
        QVERIFY(c.get<DataTable>("shift.past")->isVisible());
        QCOMPARE(c.get<DataTable>("shift.past")->selected(), std::optional(closed.id));
        QVERIFY(c.says(u"Salah kembalian"_s));
        QCOMPARE(popup([&] { c.window.go(Page::Cashier); }), u"Buka kasir"_s);
    }

    void pas()
    {
        Counter c;
        c.openRegister();
        c.count(u"200000"_s);
        QCOMPARE(c.get<QLabel>("shift.difference")->text(), u"Pas"_s);
        c.click("shift.close");
        QCOMPARE(toastText(&c.window), u"Kasir ditutup. Uangnya pas."_s);
    }

    void belumDiisi_ditolak()
    {
        Counter c;
        c.openRegister();
        c.click("shift.check");
        QVERIFY(c.says(u"Jumlah uangnya belum diisi."_s));
        QCOMPARE(c.shifts().current()->counts, 0);
        QCOMPARE(QApplication::focusWidget(), c.get<MoneyEdit>("shift.counted"));
        c.count(u"0"_s);
        QCOMPARE(c.get<QLabel>("shift.difference")->text(), u"200.000"_s);
    }

    void langsungDiketik()
    {
        Counter counter;
        counter.enter();
        clickOn(find<QAbstractButton>(&counter.window, u"rail.%1"_s.arg(int(Page::Shift))));
        auto *counted = counter.get<MoneyEdit>("shift.counted");
        QCOMPARE(QApplication::focusWidget(), counted);
        QTest::keyClick(counted, Qt::Key_Return);
        QVERIFY(!counter.says(u"Jumlah uangnya belum diisi."_s));
        whenDialog([](Dialog *dialog) {
            typeInto(find<MoneyEdit>(dialog, u"cash.amount"_s), u"20000"_s);
            typeInto(find<QLineEdit>(dialog, u"cash.note"_s), u"es"_s);
            QTest::keyClick(find<QLineEdit>(dialog, u"cash.note"_s), Qt::Key_Return);
        });
        counter.click("shift.addCash");
        QCOMPARE(QApplication::focusWidget(), counted);
        QTest::keyClicks(counted, u"180000"_s);
        QTest::keyClick(counted, Qt::Key_Return);
        counter.get<Button>("shift.close")->setFocus();
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        QVERIFY(!counter.shifts().current());
        QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        QTest::qWait(50);
        QCOMPARE(counter.shop.slips.size(), 1);
    }

    void hitungUlang()
    {
        Counter c;
        c.shop.sampleDay();
        c.openRegister();
        c.count(u"470000"_s);
        QCOMPARE(c.get<QLabel>("shift.difference")->text(), u"9.000"_s);
        QVERIFY(!c.says(u"Dihitung 2 kali"_s));
        typeInto(c.get<MoneyEdit>("shift.counted"), u"478000"_s);
        QVERIFY(!c.get<QLabel>("shift.expected")->isVisible());
        QVERIFY(!c.get<Button>("shift.close")->isEnabled());
        c.click("shift.check");
        QVERIFY(c.says(u"Dihitung 2 kali"_s));
        c.click("shift.close");
        QVERIFY(c.says(u"Dihitung 2 kali"_s));
        QTRY_COMPARE(c.shop.slips.size(), 1);
        QVERIFY(c.shop.slips[0].contains(u"Dihitung 2 kali"_s));
    }

    void adaPenjualanDiAntaranya_hitungLagi()
    {
        Counter c;
        c.openRegister();
        c.count(u"200000"_s);
        c.window.go(Page::Cashier);
        c.window.go(Page::Shift);
        QVERIFY(c.get<QLabel>("shift.expected")->isVisible());
        c.window.go(Page::Cashier);
        c.sell("mi", 1000);
        c.window.go(Page::Shift);
        QVERIFY(!c.get<QLabel>("shift.expected")->isVisible());
        QCOMPARE(c.get<MoneyEdit>("shift.counted")->text(), QString());
        c.count(u"203500"_s);
        QCOMPARE(c.get<QLabel>("shift.difference")->text(), u"Pas"_s);
    }

    void orangLain_hitunganKosong()
    {
        Counter c;
        c.openRegister();
        c.count(u"199000"_s);
        c.window.lock();
        c.openRegister(true);
        QVERIFY(!c.get<QLabel>("shift.expected")->isVisible());
        QCOMPARE(c.get<MoneyEdit>("shift.counted")->text(), QString());
    }

    void uangKeluar()
    {
        Counter c;
        c.openRegister();
        c.count(u"200000"_s);
        whenDialog([](Dialog *dialog) {
            clickOn(find<Button>(dialog, u"cash.save"_s));
            QCOMPARE(dialog->error(), u"Jumlah uangnya belum diisi."_s);
            typeInto(find<MoneyEdit>(dialog, u"cash.amount"_s), u"20000"_s);
            clickOn(find<Button>(dialog, u"cash.save"_s));
            QCOMPARE(dialog->error(), u"Isi keterangannya dulu."_s);
            typeInto(find<QLineEdit>(dialog, u"cash.note"_s), u"Beli es batu"_s);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
            QTest::keyClick(dialog, Qt::Key_Return);
        });
        c.click("shift.addCash");
        auto *moves = c.get<DataTable>("shift.moves");
        QCOMPARE(moves->rowCount(), 1);
        QCOMPARE(moves->textAt(0, 1), u"Beli es batu"_s);
        QCOMPARE(moves->textAt(0, 3), formatRupiah(-20'000));
        QVERIFY(!c.get<QLabel>("shift.expected")->isVisible());
        whenDialog([](Dialog *dialog) {
            clickOn(find<Segmented>(dialog, u"cash.kind"_s)->button(1));
            typeInto(find<MoneyEdit>(dialog, u"cash.amount"_s), u"50000"_s);
            typeInto(find<QLineEdit>(dialog, u"cash.note"_s), u"Uang receh"_s);
            clickOn(find<Button>(dialog, u"cash.save"_s));
        });
        c.click("shift.addCash");
        QCOMPARE(moves->textAt(0, 3), u"50.000"_s);
        c.count(u"230000"_s);
        QCOMPARE(c.get<QLabel>("shift.difference")->text(), u"Pas"_s);
    }

    void rincian_hanyaPemilik()
    {
        Counter c;
        c.shop.sampleDay();
        c.openRegister();
        c.count(u"479000"_s);
        QVERIFY(!c.says(u"Penjualan tunai"_s) && !c.says(u"324.500"_s));
        c.openRegister(true);
        c.count(u"479000"_s);
        for (const auto &text : {u"Penjualan tunai"_s, u"324.500"_s, u"25.000"_s, formatRupiah(-50'500)})
            QVERIFY2(c.says(text), qPrintable(text));
        c.window.lock();
        c.openRegister();
        c.count(u"479000"_s);
        c.click("shift.close");
        QVERIFY(!c.says(u"324.500"_s));
        QTRY_COMPARE(c.shop.slips.size(), 1);
        QVERIFY(!c.shop.slips[0].contains(u"324.500"_s));
        c.window.lock();
        c.openRegister(true);
        clickOn(c.get<Segmented>("shift.view")->button(1));
        QVERIFY(c.says(u"324.500"_s));
        c.click("shift.print");
        QTRY_COMPARE(c.shop.slips.size(), 2);
        QVERIFY(c.shop.slips[1].contains(u"324.500"_s));
    }

    void slip_data()
    {
        QTest::addColumn<int>("paper");
        QTest::newRow("58") << 58;
        QTest::newRow("80") << 80;
    }

    void slip()
    {
        QFETCH(int, paper);
        UiShop shop;
        shop.sampleDay();
        auto &shifts = shop.context->shifts();
        const auto id = shifts.current()->id;
        QVERIFY(shifts.count(470'000, {shop.cashier().id}).ok());
        QVERIFY(shifts.count(478'000, {shop.cashier().id}).ok());
        QVERIFY(shifts.close(478'000, 479'000, u"Salah kembalian"_s, {shop.cashier().id}).ok());
        const auto info = shop.context->settings().shop();
        const auto text = [&](const std::optional<ShiftTotals> &totals) {
            return ShiftSlip(info, *shifts.shift(id), shifts.handMoves(id), totals, paper).lines();
        };
        const auto after = [](const QStringList &lines, const QString &label) { return lines.value(lines.indexOf(label) + 1); };
        const auto simple = text({});
        QCOMPARE(simple.first(), u"Toko Berkah"_s);
        QCOMPARE(after(simple, u"Modal awal"_s), u"200.000"_s);
        QCOMPARE(after(simple, u"Beli es batu"_s), formatRupiah(-20'000));
        QCOMPARE(after(simple, u"Seharusnya"_s), u"479.000"_s);
        QCOMPARE(after(simple, u"Hasil hitungan"_s), u"478.000"_s);
        QCOMPARE(after(simple, u"Kurang"_s), u"1.000"_s);
        QVERIFY(simple.contains(u"Dihitung 2 kali"_s));
        QVERIFY(simple.join(u' ').contains(u"Catatan: Salah kembalian"_s));
        QVERIFY(simple.join(u' ').contains(u"23/12/2026"_s));
        QVERIFY(simple.contains(u"Rina"_s));
        QVERIFY(!simple.contains(u"Penjualan tunai"_s));
        const auto full = text(shifts.totals(id));
        QCOMPARE(after(full, u"Penjualan tunai"_s), u"324.500"_s);
        QCOMPARE(after(full, u"Cicilan tunai"_s), u"25.000"_s);
        QCOMPARE(after(full, u"Uang dikembalikan"_s), formatRupiah(-50'500));
    }

    void printerGagal_tetapTertutup()
    {
        Counter c;
        c.shop.printError = Error{ErrorCode::PrintFailed};
        c.openRegister();
        c.count(u"200000"_s);
        c.click("shift.close");
        QVERIFY(!c.shifts().current());
        QTRY_VERIFY(toastText(&c.window).contains(u"Slipnya bisa dicetak lagi"_s));
        c.shop.printError.reset();
        c.click("shift.print");
        QTRY_COMPARE(c.shop.slips.size(), 2);
    }

    void tanpaPrinter_tidakMencetak()
    {
        Counter c;
        for (const auto &settings : {ReceiptSettings{{}, 58, true}, ReceiptSettings{u"POS-58"_s, 58, false}}) {
            QVERIFY(c.shop.context->settings().setReceipt(settings).ok());
            c.openRegister();
            if (!c.shifts().current())
                QVERIFY(c.shifts().open(200'000, {c.shop.cashier().id}).ok());
            c.window.go(Page::Shift);
            c.count(u"200000"_s);
            c.click("shift.close");
            QTest::qWait(30);
            QCOMPARE(toastText(&c.window), u"Kasir ditutup. Uangnya pas."_s);
        }
        QVERIFY(c.shop.slips.isEmpty());
    }

    void yangLama()
    {
        Counter c;
        for (int day = 0; day < 3; ++day) {
            if (!c.shifts().current())
                QVERIFY(c.shifts().open(200'000 + day, {c.shop.owner().id}).ok());
            QVERIFY(c.shifts().close(200'000 + day, 200'000 + day, {}, {c.shop.cashier().id}).ok());
            c.shop.clock->t = c.shop.clock->t.addDays(1);
        }
        auto *view = c.get<Segmented>("shift.view");
        auto *past = c.get<DataTable>("shift.past");
        popup([&] { c.openRegister(); });
        clickOn(view->button(1));
        QCOMPARE(past->rowCount(), 1);
        popup([&] { c.openRegister(true); });
        QVERIFY(c.says(u"Kasir belum dibuka"_s));
        clickOn(view->button(1));
        QCOMPARE(past->rowCount(), 3);
        QVERIFY(c.says(u"200.002"_s));
        QTest::mouseClick(past->viewport(), Qt::LeftButton, {}, past->visualRect(past->model()->index(2, 0)).center());
        QVERIFY(c.says(u"200.000"_s) && !c.says(u"200.002"_s));
        c.click("shift.print");
        QTRY_COMPARE(c.shop.slips.size(), 1);
        QVERIFY(c.shop.slips[0].contains(u"200.000"_s));
    }

    void bahasaDiganti()
    {
        Counter c;
        c.shop.sampleDay();
        LanguageManager language;
        c.openRegister();
        c.count(u"478000"_s);
        language.set(u"en"_s);
        QVERIFY(c.says(u"Short"_s));
        QVERIFY(c.says(u"Expected"_s));
        QCOMPARE(c.get<MoneyEdit>("shift.counted")->value(), 478'000);
        language.set(u"id"_s);
    }
};

KS_UI_TEST_MAIN(TstUiShift)
#include "tst_ui_shift.moc"
