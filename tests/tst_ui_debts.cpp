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
    void fillCart()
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
        QTest::qWait(650);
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
        QCOMPARE(till.get<QLabel>("pay.debt")->text(), u"97.000"_s);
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

    void enterDuaKali_belumMenyimpan()
    {
        DebtTill till;
        till.fillCart();
        till.shortcut(Qt::Key_F12);
        chooseCustomer(u"ani"_s);
        till.shortcut(Qt::Key_4, Qt::ControlModifier);
        QVERIFY(till.get<Button>("pay.finish")->isEnabled());
        till.shortcut(Qt::Key_Return);
        till.press(Qt::Key_Return, u"\r"_s, 30, true);
        QCOMPARE(till.sales(), 0);
        QTest::qWait(650);
        till.press(Qt::Key_Return, u"\r"_s, 30, true);
        QCOMPARE(till.sales(), 0);
        till.shortcut(Qt::Key_Return);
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
            QVERIFY(!find<Button>(dialog, u"customer.pick"_s)->isEnabled());
            QTest::keyClick(search, Qt::Key_Return);
            QVERIFY(dialog->isVisible());
            for (int i = 0; i < 3; ++i)
                QTest::keyClick(search, Qt::Key_Down);
            QVERIFY(find<Button>(dialog, u"customer.pick"_s)->isEnabled());
            QTest::keyClick(search, Qt::Key_Return);
        });
        till.shortcut(Qt::Key_4, Qt::ControlModifier);
        QVERIFY(says(&till.window, u"Pak Budi"_s));
    }

    void namaMirip_tidakSalahOrang()
    {
        DebtTill till;
        const auto wati = till.add(u"Wati"_s), ati = till.add(u"Ati"_s);
        QVERIFY(till.shop.context->customers().correctDebt(wati, 50'000, u"x"_s, {till.shop.owner().id}).ok());
        till.fillCart();
        till.payOnCredit(u"ati"_s);
        till.shortcut(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
        QCOMPARE(debtOf(till.shop.context->db(), ati), 97'000);
        QCOMPARE(debtOf(till.shop.context->db(), wati), 50'000);
    }

    void namaBaru_bagianDariNamaLain()
    {
        DebtTill till;
        const auto wati = till.add(u"Wati"_s);
        till.fillCart();
        till.shortcut(Qt::Key_F12);
        whenDialog([](Dialog *dialog) {
            auto *search = find<QLineEdit>(dialog, u"customer.search"_s);
            typeInto(search, u"Ati"_s);
            QCOMPARE(find<DataTable>(dialog, u"customer.table"_s)->rowCount(), 1);
            QCOMPARE(find<Button>(dialog, u"customer.pick"_s)->label(), u"Pelanggan baru"_s);
            QVERIFY(!find<Button>(dialog, u"customer.new"_s)->isVisible());
            QTest::keyClick(search, Qt::Key_Down);
            QCOMPARE(find<Button>(dialog, u"customer.pick"_s)->label(), u"Pilih"_s);
            typeInto(search, u"Ati"_s);
            whenDialog([](Dialog *form) {
                auto *name = find<QLineEdit>(form, u"customer.name"_s);
                QCOMPARE(name->text(), u"Ati"_s);
                QVERIFY(says(form, u"Sudah ada Wati. Kalau orangnya sama, pilih Kembali."_s));
                QTest::keyClick(name, Qt::Key_Return); // Enter kedua yang terlalu cepat
                QVERIFY(form->isVisible());
                QTest::qWait(650);
                QTest::keyClick(name, Qt::Key_Return);
            });
            QTest::keyClick(search, Qt::Key_Return);
        });
        till.shortcut(Qt::Key_4, Qt::ControlModifier);
        QTest::qWait(650);
        till.shortcut(Qt::Key_Return);
        QCOMPARE(debtOf(till.shop.context->db(), wati), 0);
        QCOMPARE(till.shop.context->customers().list(u"ati"_s).first().debt, 97'000);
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
        till.shortcut(Qt::Key_1, Qt::ControlModifier);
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
            QVERIFY(dialog->isVisible());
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
        till.human(u"mi"_s);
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
        till.shortcut(Qt::Key_Return);
        till.fillCart();
        till.shortcut(Qt::Key_F12);
        QCOMPARE(till.get<Segmented>("pay.method")->current(), 0);
        whenDialog([](Dialog *dialog) { clickOn(dialog->back()); });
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
            QVERIFY(says(dialog, u"Rp35.000 tidak ikut dikembalikan karena kasbonnya pernah dikoreksi. Kalau sebenarnya sudah dibayar, serahkan uangnya dan catat sebagai Uang keluar di Tutup kasir."_s));
            QVERIFY(!says(dialog, u"berkurang"_s));
            clickOn(find<Button>(dialog, u"void.confirm"_s));
        });
        clickOn(till.get<Button>("history.void"));
        QVERIFY(toastText(&till.window).endsWith(u"Kembalikan uang tunai Rp62.000 ke pembeli."_s));
        QCOMPARE(table->textAt(0, 5), u"Batal"_s);
        QCOMPARE(till.debt(), 0);
    }

    void layar_daftarDanRincian()
    {
        DebtTill till(true);
        const auto day = till.shop.sampleDay(SampleDay::WithoutReturn);
        QCOMPARE(day.ani, till.ani);
        till.window.go(Page::Debts);
        auto *table = till.get<DataTable>("debts.table");
        QCOMPARE(table->rowCount(), 3);
        QCOMPARE(table->textAt(0, 0), u"Bu Ani"_s);
        QCOMPARE(table->textAt(0, 1), u"35.000"_s);
        QCOMPARE(table->textAt(0, 2), u"hari ini"_s);
        QCOMPARE(table->textAt(1, 0), u"Mbak Rini"_s);
        QCOMPARE(table->textAt(1, 1), u"Lunas"_s);
        QCOMPARE(till.get<QLabel>("debts.balance")->text(), u"Rp35.000"_s);
        QVERIFY(says(&till.window, u"0812-1111"_s));
        QVERIFY(says(&till.window, u"1 pelanggan punya kasbon, jumlahnya Rp35.000"_s));
        const auto entries = visibleTexts(till.get<QWidget>("debts.entries"));
        QCOMPARE(entries.value(0), u"Cicilan tunai"_s);
        QCOMPARE(entries.value(1), u"\u2212"_s + u"25.000"_s);
        QCOMPARE(entries.value(2), u"23 Des 16.00, Rina"_s);
        QCOMPARE(entries.value(3), u"Belanja 0006"_s);
        QCOMPARE(entries.value(4), u"+60.000"_s);
    }

    void terimaCicilan()
    {
        DebtTill till;
        till.shop.sampleDay(SampleDay::WithoutReturn);
        till.window.go(Page::Debts);
        whenDialog([&](Dialog *dialog) {
            QVERIFY(says(dialog, u"Sisa kasbonnya Rp35.000."_s));
            auto *amount = find<MoneyEdit>(dialog, u"installment.amount"_s);
            QCOMPARE(dialog->focusWidget(), amount);
            QTest::keyClick(amount, Qt::Key_Return);
            QCOMPARE(dialog->error(), u"Jumlah uangnya belum diisi."_s);
            typeInto(amount, u"35001"_s);
            QTest::keyClick(amount, Qt::Key_Return);
            QCOMPARE(dialog->error(), u"Sisa kasbonnya tinggal 35.000."_s);
            QVERIFY(dialog->isVisible());
            typeInto(amount, u"10000"_s);
            QTest::keyClick(amount, Qt::Key_Return);
        });
        clickOn(till.get<Button>("debts.pay"));
        QCOMPARE(till.debt(), 25'000);
        QCOMPARE(toastText(&till.window), u"Cicilan Rp10.000 dari Bu Ani tersimpan. Sisanya Rp25.000."_s);
        QCOMPARE(till.get<QLabel>("debts.balance")->text(), u"Rp25.000"_s);
        QCOMPARE(till.shop.context->shifts().current()->expected, 505'000);

        whenDialog([](Dialog *dialog) {
            clickOn(find<Button>(dialog, u"installment.all"_s));
            QCOMPARE(find<MoneyEdit>(dialog, u"installment.amount"_s)->value(), 25'000);
            find<Segmented>(dialog, u"installment.method"_s)->button(2)->click();
            clickOn(find<Button>(dialog, u"installment.save"_s));
        });
        clickOn(till.get<Button>("debts.pay"));
        QCOMPARE(till.debt(), 0);
        QCOMPARE(toastText(&till.window), u"Cicilan Rp25.000 dari Bu Ani tersimpan. Kasbonnya lunas."_s);
        QCOMPARE(till.get<QLabel>("debts.balance")->text(), u"Lunas"_s);
        QVERIFY(!till.get<Button>("debts.pay")->isEnabled());
        QCOMPARE(till.shop.context->shifts().current()->expected, 505'000);
        QCOMPARE(till.get<DataTable>("debts.table")->selected(), std::optional(till.ani));
    }

    void cicilan_enterDuaKali_satuCatatan()
    {
        DebtTill till;
        till.shop.sampleDay(SampleDay::WithoutReturn);
        till.window.go(Page::Debts);
        whenDialog([](Dialog *dialog) {
            auto *amount = find<MoneyEdit>(dialog, u"installment.amount"_s);
            typeInto(amount, u"5000"_s);
            QTest::keyClick(amount, Qt::Key_Return);
            QTest::keyClick(amount, Qt::Key_Return);
        });
        clickOn(till.get<Button>("debts.pay"));
        QCOMPARE(till.debt(), 30'000);
    }

    void koreksi_olehKasir()
    {
        DebtTill till;
        till.window.go(Page::Debts);
        QCOMPARE(till.get<QLabel>("debts.balance")->text(), u"Lunas"_s);
        whenDialog([](Dialog *dialog) {
            QVERIFY(says(dialog, u"Sekarang tercatat Rp0."_s));
            auto *amount = find<MoneyEdit>(dialog, u"correct.amount"_s);
            auto *note = find<QLineEdit>(dialog, u"correct.note"_s);
            auto *pin = find<PinEdit>(dialog, u"correct.pin"_s);
            auto *save = find<Button>(dialog, u"correct.save"_s);
            clickOn(save);
            QCOMPARE(dialog->error(), u"Jumlah uangnya belum diisi."_s);
            typeInto(amount, u"150000"_s);
            QVERIFY(says(dialog, u"Kasbonnya bertambah Rp150.000. Ini tidak dihitung sebagai omzet."_s));
            clickOn(save);
            QCOMPARE(dialog->error(), u"Tulis alasannya."_s);
            typeInto(note, u"Kasbon lama dari buku"_s);
            typeInto(pin, u"0000"_s);
            clickOn(save);
            QVERIFY(dialog->error().startsWith(u"PIN salah."_s));
            QCOMPARE(note->text(), u"Kasbon lama dari buku"_s);
            typeInto(pin, u"1234"_s);
            clickOn(save);
        });
        clickOn(till.get<Button>("debts.correct"));
        QCOMPARE(till.debt(), 150'000);
        const auto entry = till.shop.context->customers().entries(till.ani).first();
        QCOMPARE(entry.userName, u"Rina"_s);
        QCOMPARE(entry.approvedByName, u"Bu Siti"_s);
        const auto shown = visibleTexts(till.get<QWidget>("debts.entries"));
        QCOMPARE(shown.value(0), u"Koreksi"_s);
        QVERIFY(shown.value(2).contains(u"Rina, izin Bu Siti"_s));
        QCOMPARE(shown.value(3), u"Kasbon lama dari buku"_s);
    }

    void koreksi_olehPemilik()
    {
        DebtTill till(true);
        QVERIFY(till.shop.context->customers().correctDebt(till.ani, 60'000, u"x"_s, {till.shop.owner().id}).ok());
        till.window.go(Page::Debts);
        whenDialog([](Dialog *dialog) {
            QVERIFY(!dialog->findChild<PinEdit *>());
            typeInto(find<MoneyEdit>(dialog, u"correct.amount"_s), u"60000"_s);
            typeInto(find<QLineEdit>(dialog, u"correct.note"_s), u"Diikhlaskan"_s);
            clickOn(find<Button>(dialog, u"correct.save"_s));
            QCOMPARE(dialog->error(), u"Jumlahnya sama dengan catatan. Tidak ada yang diubah."_s);
            typeInto(find<MoneyEdit>(dialog, u"correct.amount"_s), u"0"_s);
            QVERIFY(says(dialog, u"Selisihnya dianggap tidak ditagih lagi. Kalau pelanggannya membayar, pakai Terima cicilan."_s));
            clickOn(find<Button>(dialog, u"correct.save"_s));
        });
        clickOn(till.get<Button>("debts.correct"));
        QCOMPARE(till.debt(), 0);
    }

    void ubahDanTambahPelanggan()
    {
        DebtTill till;
        till.window.go(Page::Debts);
        whenDialog([](Dialog *form) {
            typeInto(find<QLineEdit>(form, u"customer.name"_s), u"pak budi"_s);
            clickOn(find<Button>(form, u"customer.save"_s));
            QCOMPARE(form->error(), u"Nama Pak Budi sudah dipakai."_s);
            typeInto(find<QLineEdit>(form, u"customer.name"_s), u"Bu Ani Melati"_s);
            clickOn(find<Button>(form, u"customer.save"_s));
        });
        clickOn(till.get<Button>("debts.edit"));
        QVERIFY(says(&till.window, u"Bu Ani Melati"_s));
        whenDialog([](Dialog *form) {
            typeInto(find<QLineEdit>(form, u"customer.name"_s), u"Zaki"_s);
            clickOn(find<Button>(form, u"customer.save"_s));
        });
        clickOn(till.get<Button>("debts.new"));
        auto *table = till.get<DataTable>("debts.table");
        QCOMPARE(table->rowCount(), 4);
        QCOMPARE(table->textAt(3, 0), u"Zaki"_s);
        QCOMPARE(table->selected(), std::optional(table->idAt(3)));
    }

    void cariPelanggan()
    {
        DebtTill till;
        till.window.go(Page::Debts);
        auto *search = till.get<QLineEdit>("debts.search");
        auto *table = till.get<DataTable>("debts.table");
        QCOMPARE(QApplication::focusWidget(), search);
        QTest::keyClick(search, Qt::Key_Down);
        QCOMPARE(table->selected(), std::optional(table->idAt(1)));
        typeInto(search, u"0812"_s);
        QCOMPARE(table->rowCount(), 1);
        QVERIFY(says(&till.window, u"Bu Ani"_s));
        typeInto(search, u"tidak ada"_s);
        QVERIFY(says(&till.window, u"Pelanggan tidak ditemukan"_s));
        QVERIFY(!till.get<Button>("debts.pay")->isVisible());
        till.window.go(Page::Cashier);
        till.window.go(Page::Debts);
        QVERIFY(search->text().isEmpty());
        QCOMPARE(table->rowCount(), 3);
    }

    void pencarianBaru_memilihYangTeratas()
    {
        DebtTill till;
        const auto ati = till.add(u"Bu Ati"_s), wati = till.add(u"Bu Wati"_s);
        for (const auto id : {ati, wati})
            QVERIFY(till.shop.context->customers().correctDebt(id, 100'000, u"x"_s, {till.shop.owner().id}).ok());
        till.window.go(Page::Debts);
        const auto receive = [&](const QString &name) {
            typeInto(till.get<QLineEdit>("debts.search"), name);
            whenDialog([](Dialog *dialog) {
                typeInto(find<MoneyEdit>(dialog, u"installment.amount"_s), u"25000"_s);
                clickOn(find<Button>(dialog, u"installment.save"_s));
            });
            clickOn(till.get<Button>("debts.pay"));
        };
        receive(u"wati"_s);
        receive(u"Bu Ati"_s);
        QCOMPARE(debtOf(till.shop.context->db(), ati), 75'000);
        QCOMPARE(debtOf(till.shop.context->db(), wati), 75'000);
        auto *table = till.get<DataTable>("debts.table");
        QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualRect(table->model()->index(1, 0)).center());
        QCOMPARE(table->selected(), std::optional(wati));
        receive(u"bu ati"_s);
        QCOMPARE(debtOf(till.shop.context->db(), ati), 50'000);
    }

    void scan_tidakMenggantiOrangnya()
    {
        DebtTill till;
        const auto joko = till.add(u"Pak Joko"_s);
        till.window.go(Page::Debts);
        auto *search = till.get<QLineEdit>("debts.search");
        auto *table = till.get<DataTable>("debts.table");
        for (int i = 0; i < 3; ++i)
            QTest::keyClick(search, Qt::Key_Down);
        QCOMPARE(table->selected(), std::optional(joko));
        till.scan(till.barcode("mi"));
        QCOMPARE(search->text(), QString());
        QCOMPARE(table->selected(), std::optional(joko));
        QVERIFY(says(&till.window, u"Pak Joko"_s));

        till.window.go(Page::Cashier);
        till.fillCart();
        till.shortcut(Qt::Key_F12);
        whenDialog([&](Dialog *dialog) {
            auto *box = find<QLineEdit>(dialog, u"customer.search"_s);
            for (int i = 0; i < 4; ++i)
                QTest::keyClick(box, Qt::Key_Down);
            till.target = dialog->windowHandle();
            till.scan(till.barcode("mi"));
            till.target = nullptr;
            QCOMPARE(find<DataTable>(dialog, u"customer.table"_s)->selected(), std::optional(joko));
            QTest::keyClick(box, Qt::Key_Return);
        });
        till.shortcut(Qt::Key_4, Qt::ControlModifier);
        QVERIFY(says(&till.window, u"Pak Joko"_s));
    }

    void scan_setelahLunas_orangnyaTetap()
    {
        DebtTill till;
        const auto andini = till.add(u"Bu Andini"_s);
        const Actor owner{till.shop.owner().id};
        QVERIFY(till.shop.context->customers().correctDebt(andini, 60'000, u"x"_s, owner).ok());
        QVERIFY(till.shop.context->customers().correctDebt(till.ani, 35'000, u"x"_s, owner).ok());
        till.window.go(Page::Debts);
        typeInto(till.get<QLineEdit>("debts.search"), u"an"_s);
        auto *table = till.get<DataTable>("debts.table");
        QCOMPARE(table->selected(), std::optional(andini));
        whenDialog([](Dialog *dialog) {
            clickOn(find<Button>(dialog, u"installment.all"_s));
            clickOn(find<Button>(dialog, u"installment.save"_s));
        });
        clickOn(till.get<Button>("debts.pay"));
        QCOMPARE(table->selected(), std::optional(andini));
        till.scan(till.barcode("mi"));
        QCOMPARE(table->selected(), std::optional(andini));
    }

    void ubahNama_selagiDisaring()
    {
        DebtTill till;
        till.window.go(Page::Debts);
        typeInto(till.get<QLineEdit>("debts.search"), u"budi"_s);
        whenDialog([](Dialog *dialog) {
            typeInto(find<QLineEdit>(dialog, u"customer.name"_s), u"Pak Haji Maman"_s);
            QTest::keyClick(find<QLineEdit>(dialog, u"customer.name"_s), Qt::Key_Return);
        });
        clickOn(till.get<Button>("debts.edit"));
        auto *table = till.get<DataTable>("debts.table");
        QCOMPARE(table->rowCount(), 3);
        QCOMPARE(table->textAt(table->currentIndex().row(), 0), u"Pak Haji Maman"_s);
    }

    void belumAdaPelanggan()
    {
        Till till;
        till.window.go(Page::Debts);
        QVERIFY(says(&till.window, u"Belum ada pelanggan"_s));
        QVERIFY(!till.get<Button>("debts.pay")->isVisible());
    }

    void menuMenurutPeran()
    {
        Till till;
        QCOMPARE(till.window.findChild<Rail *>()->labels(), (QStringList{u"Kasir"_s, u"Riwayat"_s, u"Kasbon"_s, u"Tutup kasir"_s}));
        till.window.go(Page::Debts);
        QCOMPARE(till.window.current(), Page::Debts);
        till.scan(till.barcode("mi"));
        QCOMPARE(toastText(&till.window), u"Scan barang hanya di layar Kasir, Barang, dan Stok."_s);
        till.window.go(Page::Items);
        QCOMPARE(till.window.current(), Page::Debts);
        till.window.enter(till.shop.owner());
        QCOMPARE(till.window.findChild<Rail *>()->labels(),
                 (QStringList{u"Kasir"_s, u"Riwayat"_s, u"Kasbon"_s, u"Barang"_s, u"Stok"_s, u"Laporan"_s, u"Pengaturan"_s, u"Tutup kasir"_s}));
    }
};

KS_UI_TEST_MAIN(TstUiDebts)
#include "tst_ui_debts.moc"
