// Kasbon lewat layar: memilih pelanggan waktu membayar, struknya, dan layar Kasbon.
#include "app/screens/history.h"
#include "app/ui/table.h"
#include "till.h"

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

bool says(const QWidget *where, const QString &text)
{
    return visibleTexts(where).join(u'\n').contains(text);
}

// Ketik sesuatu di dialog pelanggan, lalu Enter.
void chooseCustomer(const QString &text)
{
    whenDialog([text](Dialog *dialog) {
        auto *search = find<QLineEdit>(dialog, u"customer.search"_s);
        typeInto(search, text);
        QTest::keyClick(search, Qt::Key_Return);
    });
}

struct DebtTill : Till
{
    explicit DebtTill(bool owner = false) : Till(owner)
    {
        ani = add(u"Bu Ani"_s, u"0812-1111"_s);
        add(u"Pak Budi"_s);
        add(u"Mbak Rini"_s);
        (void)shop.context->settings().setReceipt({u"POS-58"_s, 58, true});
    }
    using Till::add;
    qint64 add(const QString &name, const QString &phone = {})
    {
        return shop.context->customers().save({0, name, phone}, {shop.cashier().id}).value();
    }
    void fillCart() // 97.000
    {
        screen->addUnit(shop.id("minyak"), shop.item("minyak").base().id);
        whenDialog([](Dialog *dialog) {
            typeInto(find<QtyEdit>(dialog, u"qty.value"_s), u"5"_s);
            QTest::keyClick(find<QtyEdit>(dialog, u"qty.value"_s), Qt::Key_Return);
        });
        screen->addUnit(shop.id("beras"), shop.item("beras").base().id);
        QCOMPARE(get<QLabel>("cart.total")->text(), u"Rp97.000"_s);
    }
    void payOnCredit(const QString &customer)
    {
        shortcut(Qt::Key_F12);
        chooseCustomer(customer);
        shortcut(Qt::Key_4, Qt::ControlModifier);
        QTest::qWait(650); // Enter dari dialognya sudah lewat
    }
    Rupiah debt() { return debtOf(shop.context->db(), ani); }

    qint64 ani = 0;
};

} // namespace

class TstUiDebts : public QObject
{
    Q_OBJECT
private slots:
    void kasbon_ctrl4()
    {
        DebtTill till;
        till.fillCart();
        till.payOnCredit(u"ani"_s);
        QCOMPARE(QApplication::focusWidget(), till.get<MoneyEdit>("pay.down"));
        QVERIFY(says(&till.window, u"Bu Ani"_s));
        QCOMPARE(till.get<Button>("pay.finish")->label(), u"Catat kasbon"_s);
        QCOMPARE(till.get<QLabel>("pay.debt")->text(), u"97.000"_s); // belum ada uang muka
        till.human(u"37000"_s);
        QCOMPARE(till.get<QLabel>("pay.debt")->text(), u"60.000"_s);
        till.shortcut(Qt::Key_Return);
        QVERIFY(says(&till.window, u"Kasbon Bu Ani"_s));
        QCOMPARE(till.get<QLabel>("done.change")->text(), u"Rp60.000"_s);
        QCOMPARE(till.debt(), 60'000);
        QTRY_COMPARE(till.shop.printed.size(), 1);
        QCOMPARE(till.shop.printed.first().customer, u"Bu Ani"_s);
        QCOMPARE(till.shop.printed.first().debt, 60'000);
        QCOMPARE(till.shop.printed.first().tendered, 37'000);
    }

    // Enter kedua di dialog pelanggan jatuh ke isian uang muka. Kasbonnya belum boleh tersimpan.
    void enterDuaKali_belumMenyimpan()
    {
        DebtTill till;
        till.fillCart();
        till.shortcut(Qt::Key_F12);
        chooseCustomer(u"ani"_s);
        till.shortcut(Qt::Key_4, Qt::ControlModifier);
        QVERIFY(till.get<Button>("pay.finish")->isEnabled());
        till.shortcut(Qt::Key_Return);
        till.press(Qt::Key_Return, u"\r"_s, 30, true); // Enter yang ditahan
        QCOMPARE(till.sales(), 0);
        QTest::qWait(650);
        till.press(Qt::Key_Return, u"\r"_s, 30, true);
        QCOMPARE(till.sales(), 0);
        till.shortcut(Qt::Key_Return); // yang ini disengaja
        QCOMPARE(till.sales(), 1);
        QCOMPARE(till.debt(), 97'000);
    }

    void lewatMouse()
    {
        DebtTill till;
        till.fillCart();
        clickOn(till.get<Button>("cart.pay"));
        whenDialog([](Dialog *dialog) {
            auto *table = find<DataTable>(dialog, u"customer.table"_s);
            QCOMPARE(table->rowCount(), 3);
            QCOMPARE(table->textAt(1, 0), u"Mbak Rini"_s);
            QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualRect(table->model()->index(1, 0)).center());
        });
        clickOn(till.get<Segmented>("pay.method")->button(3));
        QVERIFY(says(&till.window, u"Mbak Rini"_s));

        // Ganti pelanggannya.
        chooseCustomer(u"budi"_s);
        clickOn(till.get<Button>("pay.customer"));
        QVERIFY(says(&till.window, u"Pak Budi"_s));
        QTest::qWait(650);
        clickOn(till.get<Button>("pay.finish"));
        QCOMPARE(till.shop.context->customers().list(u"budi"_s).first().debt, 97'000);
    }

    void panahMemilihDariKolomCari()
    {
        DebtTill till;
        till.fillCart();
        till.shortcut(Qt::Key_F12);
        whenDialog([](Dialog *dialog) {
            auto *search = find<QLineEdit>(dialog, u"customer.search"_s);
            QCOMPARE(dialog->focusWidget(), search);
            QTest::keyClick(search, Qt::Key_Down);
            QTest::keyClick(search, Qt::Key_Down);
            QTest::keyClick(search, Qt::Key_Return);
        });
        till.shortcut(Qt::Key_4, Qt::ControlModifier);
        QVERIFY(says(&till.window, u"Pak Budi"_s));
    }

    void tanpaPelanggan()
    {
        DebtTill till;
        till.fillCart();
        till.shortcut(Qt::Key_F12);
        whenDialog([](Dialog *dialog) { clickOn(dialog->back()); });
        till.shortcut(Qt::Key_4, Qt::ControlModifier);
        QCOMPARE(till.get<Button>("pay.customer")->label(), u"Pilih pelanggan"_s);
        QVERIFY(!till.get<Button>("pay.finish")->isEnabled());
        till.shortcut(Qt::Key_1, Qt::ControlModifier); // berubah pikiran: tunai
        QTest::qWait(650);
        till.shortcut(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
        QCOMPARE(till.debt(), 0);
    }

    void pelangganBaru_dariPencarian()
    {
        DebtTill till;
        till.fillCart();
        till.shortcut(Qt::Key_F12);
        whenDialog([](Dialog *dialog) {
            auto *search = find<QLineEdit>(dialog, u"customer.search"_s);
            typeInto(search, u"Pak Joko"_s);
            QVERIFY(says(dialog, u"Pelanggan tidak ditemukan"_s));
            QCOMPARE(find<Button>(dialog, u"customer.pick"_s)->label(), u"Pelanggan baru"_s);
            QVERIFY(!find<Button>(dialog, u"customer.new"_s)->isVisible());
            whenDialog([](Dialog *form) {
                QCOMPARE(find<QLineEdit>(form, u"customer.name"_s)->text(), u"Pak Joko"_s);
                typeInto(find<QLineEdit>(form, u"customer.phone"_s), u"0813"_s);
                QTest::keyClick(find<QLineEdit>(form, u"customer.phone"_s), Qt::Key_Return);
            });
            QTest::keyClick(search, Qt::Key_Return);
        });
        till.shortcut(Qt::Key_4, Qt::ControlModifier);
        QVERIFY(says(&till.window, u"Pak Joko"_s));
        QCOMPARE(till.shop.context->customers().list(u"joko"_s).first().phone, u"0813"_s);
    }

    void pelangganBaru_namaKembar()
    {
        DebtTill till;
        till.fillCart();
        till.shortcut(Qt::Key_F12);
        whenDialog([](Dialog *dialog) {
            whenDialog([](Dialog *form) {
                auto *name = find<QLineEdit>(form, u"customer.name"_s);
                clickOn(find<Button>(form, u"customer.save"_s));
                QCOMPARE(form->error(), u"Nama belum diisi."_s);
                typeInto(name, u"bu ani"_s);
                clickOn(find<Button>(form, u"customer.save"_s));
                QCOMPARE(form->error(), u"Nama Bu Ani sudah dipakai."_s);
                QCOMPARE(form->focusWidget(), name);
                clickOn(form->back());
            });
            clickOn(find<Button>(dialog, u"customer.new"_s));
            clickOn(dialog->back());
        });
        till.shortcut(Qt::Key_4, Qt::ControlModifier);
        QCOMPARE(till.shop.context->customers().list().size(), 3);
    }

    void uangCukup()
    {
        DebtTill till;
        till.fillCart();
        till.payOnCredit(u"ani"_s);
        till.human(u"97000"_s);
        QVERIFY(says(&till.window, u"Uangnya sudah cukup. Pakai Tunai saja."_s));
        QVERIFY(!till.get<Button>("pay.finish")->isEnabled());
        till.shortcut(Qt::Key_Return);
        QCOMPARE(till.sales(), 0);
        typeInto(till.get<MoneyEdit>("pay.down"), u"96999"_s);
        QVERIFY(till.get<Button>("pay.finish")->isEnabled());
    }

    void scan_tidakMengisiApaPun()
    {
        DebtTill till;
        till.fillCart();
        till.shortcut(Qt::Key_F12);
        whenDialog([&](Dialog *dialog) {
            till.target = dialog->windowHandle();
            till.scan(till.barcode("mi"));
            till.target = nullptr;
            QCOMPARE(find<QLineEdit>(dialog, u"customer.search"_s)->text(), QString());
            QVERIFY(dialog->isVisible()); // Enter dari scanner tidak memilih siapa pun
            clickOn(dialog->back());
        });
        till.shortcut(Qt::Key_4, Qt::ControlModifier);
        QVERIFY(!till.get<Button>("pay.finish")->isEnabled());

        chooseCustomer(u"ani"_s);
        clickOn(till.get<Button>("pay.customer"));
        QTest::qWait(650);
        till.human(u"5000"_s);
        till.scan(till.barcode("mi"));
        QCOMPARE(till.get<MoneyEdit>("pay.down")->value(), 5000);
        QCOMPARE(till.sales(), 0);
    }

    void ketikanNyasar()
    {
        DebtTill till;
        till.fillCart();
        till.payOnCredit(u"ani"_s);
        till.human(u"mi"_s); // mengira masih di layar jualan
        till.press(Qt::Key_Return, u"\r"_s, 400);
        QCOMPARE(till.sales(), 0);
        QVERIFY(toastText(&till.window).startsWith(u"Pembayarannya belum selesai."_s));
    }

    void pembeliBerikutnya_mulaiDariTunai()
    {
        DebtTill till;
        till.fillCart();
        till.payOnCredit(u"ani"_s);
        till.human(u"37000"_s);
        till.shortcut(Qt::Key_Return);
        QTest::qWait(650);
        till.shortcut(Qt::Key_Return); // transaksi baru
        till.fillCart();
        till.shortcut(Qt::Key_F12);
        QCOMPARE(till.get<Segmented>("pay.method")->current(), 0);
        whenDialog([](Dialog *dialog) { clickOn(dialog->back()); }); // pelanggannya ditanyakan lagi
        till.shortcut(Qt::Key_4, Qt::ControlModifier);
        QVERIFY(till.get<MoneyEdit>("pay.down")->text().isEmpty());
        QVERIFY(!till.get<Button>("pay.finish")->isEnabled());
    }

    void riwayatDanPembatalan()
    {
        DebtTill till(true);
        till.fillCart();
        till.payOnCredit(u"ani"_s);
        till.human(u"37000"_s);
        till.shortcut(Qt::Key_Return);
        QVERIFY(till.shop.context->customers().payInstallment(till.ani, 25'000, PayMethod::Cash, {till.shop.owner().id}).ok());

        till.window.go(Page::History);
        auto *table = till.get<DataTable>("history.table");
        QCOMPARE(table->textAt(0, 3), u"Kasbon"_s);
        QCOMPARE(table->textAt(0, 5), u"Kasbon"_s);
        whenDialog([](Dialog *dialog) {
            QVERIFY(says(dialog, u"Kasbon Bu Ani berkurang Rp35.000."_s));
            QVERIFY(says(dialog, u"Kembalikan uang tunai Rp62.000 ke pembeli."_s));
            QVERIFY(!find<Segmented>(dialog, u"void.refund"_s)->isVisible());
            clickOn(dialog->back());
        });
        clickOn(till.get<Button>("history.void"));
        QCOMPARE(till.debt(), 35'000);

        QVERIFY(till.shop.context->customers().correctDebt(till.ani, 0, u"Diikhlaskan"_s, {till.shop.owner().id}).ok());
        whenDialog([](Dialog *dialog) {
            QVERIFY(says(dialog, u"Kembalikan uang tunai Rp62.000 ke pembeli."_s));
            QVERIFY(says(dialog, u"Kasbon Rp35.000 pernah dikoreksi tanpa pembayaran, jadi tidak ikut dikembalikan."_s));
            QVERIFY(!says(dialog, u"berkurang"_s));
            clickOn(find<Button>(dialog, u"void.confirm"_s));
        });
        clickOn(till.get<Button>("history.void"));
        QCOMPARE(table->textAt(0, 5), u"Batal"_s);
        QCOMPARE(till.debt(), 0);
    }
};

KS_UI_TEST_MAIN(TstUiDebts)
#include "tst_ui_debts.moc"
