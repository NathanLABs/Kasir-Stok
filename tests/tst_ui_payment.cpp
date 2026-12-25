#include "app/dialogs/discount.h"
#include "app/mainwindow.h"
#include "app/screens/cashier.h"
#include "app/screens/rack.h"
#include "app/ui/controls.h"
#include "uisupport.h"

#include <QImage>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

struct Till
{
    Till() : window(*shop.context)
    {
        window.enter(shop.cashier());
        window.resize(1366, 688);
        window.show();
        if (!QTest::qWaitForWindowActive(&window))
            qFatal("Jendela tidak aktif");
        screen = window.findChild<CashierScreen *>();
    }

    // Keranjang di mockup, total 125.000.
    void fill()
    {
        Cart cart = Cart::fresh();
        for (const auto &[key, qty] : {std::pair{"mi", 5000}, std::pair{"telur", 500}, std::pair{"beras", 2000}, std::pair{"minyak", 1000},
                                       std::pair{"gula", 1000}, std::pair{"kopi", 1000}, std::pair{"teh", 2000}})
            cart.lines << CartLine{shop.id(key), shop.item(key).base().id, qty};
        cart.discount = 2000;
        screen->setCart(cart);
    }
    void key(Qt::Key k) { QTest::keyClick(QApplication::focusWidget() ? QApplication::focusWidget() : &window, k); }
    template <class T>
    T *get(const char *name) { return find<T>(&window, QString::fromLatin1(name)); }
    qint64 sales() { return shop.context->reports().summary({{2026, 12, 23}, {2026, 12, 23}}).sales; }

    UiShop shop;
    MainWindow window;
    CashierScreen *screen;
};

} // namespace

class TstUiPayment : public QObject
{
    Q_OBJECT
private slots:
    void uangPas_duaTombol()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        QVERIFY(till.get<MoneyEdit>("pay.received")->hasFocus());
        till.key(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
        QCOMPARE(till.get<QLabel>("done.change")->text(), u"Rp0"_s);
        QVERIFY(till.get<Button>("done.new")->hasFocus());
        QVERIFY(visibleTexts(&till.window).contains(u"Transaksi 0001 tersimpan"_s));
    }

    // Banyak orang mengklik dua kali. Tombol Terima uang muncul di tempat yang sama dengan tombol Bayar.
    void klikDuaKaliBayar_tidakMenyelesaikan()
    {
        const HumanClicks clicks;
        Till till;
        till.fill();
        const auto *pay = till.get<Button>("cart.pay");
        const auto where = pay->mapTo(&till.window, pay->rect().center());
        for (int i = 0; i < 2; ++i)
            QTest::mouseClick(till.window.windowHandle(), Qt::LeftButton, {}, where);
        QCOMPARE(till.sales(), 0);
        QVERIFY(till.get<MoneyEdit>("pay.received")->isVisible());
        clicks.wait();
        QTest::mouseClick(till.window.windowHandle(), Qt::LeftButton, {}, where); // yang ini disengaja
        QCOMPARE(till.sales(), 1);
    }

    // Dua klik cepat di rak berarti dua barang, juga waktu kembalian transaksi sebelumnya masih tampil.
    void klikCepatDiRak_setelahTransaksi()
    {
        const HumanClicks clicks;
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        till.key(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
        auto *rack = till.get<RackView>("cashier.rack");
        const auto where = rack->viewport()->mapTo(&till.window, rack->tileRect(till.shop.id("mi")).center());
        for (int i = 0; i < 2; ++i)
            QTest::mouseClick(till.window.windowHandle(), Qt::LeftButton, {}, where);
        QCOMPARE(till.screen->cart().lines.size(), 1);
        QCOMPARE(till.screen->cart().lines[0].qty, 2000);
    }

    // Tombol Ditahan ada di tempat yang sama dengan tombol Kembali.
    void klikDuaKaliKembali_tidakMembukaDitahan()
    {
        const HumanClicks clicks;
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        const auto *back = till.get<Button>("pay.back");
        const auto where = back->mapTo(&till.window, back->rect().center());
        bool opened = false;
        QTimer::singleShot(300, qApp, [&] {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                opened = true;
                dialog->reject();
            }
        });
        for (int i = 0; i < 2; ++i)
            QTest::mouseClick(till.window.windowHandle(), Qt::LeftButton, {}, where);
        QTest::qWait(350);
        QVERIFY(!opened);
        QVERIFY(till.get<Button>("cart.pay")->isVisible());
        QCOMPARE(till.window.childAt(where), till.get<Button>("cart.held")); // tempatnya memang sama
    }

    // Belanja grosir 8,9 juta dibayar satu ikat uang 10 juta.
    void belanjaBesar_kembalianSejutaLebihBoleh()
    {
        Till till;
        const auto mi = till.shop.item("mi").base().id;
        const Actor owner{till.shop.owner().id};
        QVERIFY(till.shop.context->stock().receive(till.shop.id("mi"), mi, 3'000'000, 8'000'000, owner).ok());
        Cart cart = Cart::fresh();
        cart.lines << CartLine{till.shop.id("mi"), mi, 2'543'000}; // 8.900.500
        till.screen->setCart(cart);
        till.key(Qt::Key_F12);
        typeInto(till.get<MoneyEdit>("pay.received"), u"10000000"_s);
        QCOMPARE(till.get<QLabel>("pay.changeLabel")->text(), u"Kembalian"_s);
        till.key(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
    }

    void uangTerlaluBesar_ditolak()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        auto *received = till.get<MoneyEdit>("pay.received");
        for (const auto &wrong : {u"8990000001280"_s, u"96385074"_s, u"1500000"_s}) { // dua barcode, dan kelebihan satu nol
            typeInto(received, wrong);
            QVERIFY(!till.get<Button>("pay.finish")->isEnabled());
            QCOMPARE(till.get<QLabel>("pay.changeLabel")->text(), u"Cek lagi angkanya"_s);
            till.key(Qt::Key_Return);
            QCOMPARE(till.sales(), 0);
        }
        QTest::keyClicks(received, u"150000"_s); // langsung menggantikan yang salah
        QCOMPARE(till.get<QLabel>("pay.change")->text(), u"25.000"_s);
        till.key(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
    }

    void kembalian_besar()
    {
        Till till;
        till.fill();
        clickOn(till.get<Button>("cart.pay"));
        QTest::keyClicks(till.get<MoneyEdit>("pay.received"), u"150000"_s);
        QCOMPARE(till.get<QLabel>("pay.change")->text(), u"25.000"_s);
        QCOMPARE(till.get<QLabel>("pay.changeLabel")->text(), u"Kembalian"_s);
        till.key(Qt::Key_Return);
        QCOMPARE(till.get<QLabel>("done.change")->text(), u"Rp25.000"_s);
        const auto row = till.shop.context->sales().list(u"2026-12-23"_s).first();
        const auto receipt = till.shop.context->sales().receipt(row.id);
        QCOMPARE(receipt->tendered, 150000);
        QCOMPARE(receipt->cashier, u"Rina"_s);
    }

    void uangKurang_tombolMati()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        QTest::keyClicks(till.get<MoneyEdit>("pay.received"), u"100000"_s);
        QCOMPARE(till.get<QLabel>("pay.changeLabel")->text(), u"Masih kurang"_s);
        QCOMPARE(till.get<QLabel>("pay.change")->text(), u"25.000"_s);
        QVERIFY(!till.get<Button>("pay.finish")->isEnabled());
        till.key(Qt::Key_Return);
        QCOMPARE(till.sales(), 0);
    }

    void uangCepat()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        QStringList labels;
        for (int i = 0; i < 4; ++i)
            labels << till.get<Button>(qPrintable(u"pay.quick.%1"_s.arg(i)))->label();
        QCOMPARE(labels, (QStringList{u"Uang pas"_s, u"130.000"_s, u"150.000"_s, u"200.000"_s}));
        clickOn(till.get<Button>("pay.quick.3"));
        QCOMPARE(till.get<QLabel>("pay.change")->text(), u"75.000"_s);
        clickOn(till.get<Button>("pay.quick.0"));
        QCOMPARE(till.get<QLabel>("pay.change")->text(), u"0"_s);
        QCOMPARE(till.get<MoneyEdit>("pay.received")->text(), QString());
    }

    void enterBeruntun_satuTransaksiDanKembalianTetapTerlihat()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        QTest::keyClicks(till.get<MoneyEdit>("pay.received"), u"150000"_s);
        till.key(Qt::Key_Return);
        till.key(Qt::Key_Return); // tombol tertekan dua kali, atau Enter dari scanner
        till.key(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
        QVERIFY(till.get<QLabel>("done.change")->isVisible());
    }

    void enterDitahan_kembalianTetapTerlihat()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        till.key(Qt::Key_Return);
        QTest::qWait(700);
        QKeyEvent held(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, u"\r"_s, true);
        QCoreApplication::sendEvent(QApplication::focusWidget(), &held);
        QVERIFY(till.get<QLabel>("done.change")->isVisible());
        QCOMPARE(till.sales(), 1);
    }

    void totalSangatBesar_tidakTerpotong()
    {
        Till till;
        Cart cart = Cart::fresh();
        cart.lines << CartLine{till.shop.id("mi"), till.shop.item("mi").base().id, 99'000'000};
        QVERIFY(till.shop.context->stock().receive(till.shop.id("mi"), till.shop.item("mi").base().id, 99'000'000, 290'000'000, {till.shop.owner().id}).ok());
        till.screen->setCart(cart);
        const auto fits = [&](const char *name) {
            const auto *label = till.get<FitLabel>(name);
            const QFontMetrics metrics(theme::font(label->fittedPixels(), 800));
            return label->visibleRegion().boundingRect() == label->rect() && metrics.horizontalAdvance(label->text()) <= label->width();
        };
        QCOMPARE(till.get<QLabel>("cart.total")->text(), u"Rp346.500.000"_s);
        QVERIFY(fits("cart.total"));
        till.key(Qt::Key_F12);
        QVERIFY(fits("pay.total"));
        QTest::keyClicks(till.get<MoneyEdit>("pay.received"), u"900000000000"_s);
        QVERIFY(fits("pay.change"));
        till.get<MoneyEdit>("pay.received")->setValue(347'400'000);
        till.key(Qt::Key_Return);
        QCOMPARE(till.get<QLabel>("done.change")->text(), u"Rp900.000"_s);
        QVERIFY(fits("done.change"));
    }

    void transaksiBaru_enter()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        till.key(Qt::Key_Return);
        QTest::qWait(700);
        till.key(Qt::Key_Return);
        QVERIFY(till.screen->cart().lines.isEmpty());
        QVERIFY(till.get<QLineEdit>("cashier.search")->hasFocus());
        QVERIFY(visibleTexts(&till.window).contains(u"Keranjang masih kosong"_s));
        // Stok di rak ikut turun.
        for (const auto &item : till.screen->findChild<RackView *>()->items()) {
            if (item.id == till.shop.id("mi"))
                QCOMPARE(item.stockQty, 91000);
        }
    }

    void escKembali_isianTidakTersimpan()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        till.key(Qt::Key_Escape);
        QVERIFY(till.get<Button>("cart.pay")->isVisible());
        QCOMPARE(till.screen->cart().lines.size(), 7);
        QCOMPARE(till.sales(), 0);
    }

    // Setelah memilih dengan mouse, keyboard langsung dipakai untuk langkah berikutnya.
    void caraBayarDipilihDenganMouse_keyboardLangsungBerlaku()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        auto *method = till.get<Segmented>("pay.method");
        clickOn(method->button(1)); // QRIS
        clickOn(method->button(0)); // kembali ke Tunai
        QTest::keyClicks(QApplication::focusWidget(), u"150000"_s);
        QCOMPARE(till.get<MoneyEdit>("pay.received")->text(), u"150.000"_s);
        clickOn(method->button(0)); // yang sudah aktif diklik lagi
        QVERIFY(till.get<MoneyEdit>("pay.received")->hasFocus());
        QCOMPARE(till.get<MoneyEdit>("pay.received")->text(), u"150.000"_s);
        clickOn(method->button(2)); // Transfer
        till.key(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
        QVERIFY(visibleTexts(&till.window).contains(u"Transfer Rp125.000 diterima"_s));
    }

    void caraBayarDenganTombolPanah_tetapDiDeretannya()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        auto *method = till.get<Segmented>("pay.method");
        method->button(0)->setFocus();
        till.key(Qt::Key_Right);
        QCOMPARE(method->current(), 1);
        QVERIFY(method->button(1)->hasFocus());
        till.key(Qt::Key_Right);
        QCOMPARE(method->current(), 2);
    }

    void qris_gambarAtauTempatKosong()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        till.get<Segmented>("pay.method")->button(1)->click();
        auto texts = visibleTexts(&till.window);
        QVERIFY(texts.contains(u"Gambar QRIS toko belum diisi"_s));
        QCOMPARE(till.get<Button>("pay.finish")->label(), u"Uang sudah masuk"_s);
        QVERIFY(!till.get<MoneyEdit>("pay.received")->isVisible());

        QImage picture(400, 400, QImage::Format_RGB32);
        picture.fill(Qt::black);
        QByteArray png;
        QBuffer buffer(&png);
        buffer.open(QIODevice::WriteOnly);
        picture.save(&buffer, "PNG");
        QVERIFY(till.shop.context->settings().setAsset(AssetKey::Qris, png).ok());
        till.key(Qt::Key_Escape);
        clickOn(till.get<Button>("cart.pay"));
        till.get<Segmented>("pay.method")->button(1)->click();
        QVERIFY(!visibleTexts(&till.window).contains(u"Gambar QRIS toko belum diisi"_s));
        QVERIFY(!till.get<QLabel>("pay.qris")->pixmap().isNull());
        till.key(Qt::Key_Return);
        QCOMPARE(till.shop.context->sales().list(u"2026-12-23"_s).first().method, PayMethod::Qris);
        QVERIFY(visibleTexts(&till.window).contains(u"QRIS Rp125.000 diterima"_s));
    }

    void caraBayar_kembaliKeTunaiTiapTransaksi()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        till.get<Segmented>("pay.method")->button(2)->click();
        QVERIFY(visibleTexts(&till.window).join(u'|').contains(u"Cek rekening toko dulu"_s));
        till.key(Qt::Key_Escape);
        till.key(Qt::Key_F12);
        QCOMPARE(till.get<Segmented>("pay.method")->current(), 0);
    }

    void hargaBerubah_kembaliKeKeranjang()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        auto item = till.shop.item("mi");
        item.units[0].price = 4000;
        QVERIFY(till.shop.context->catalog()
                    .saveItem({item.id, item.name, item.categoryId, item.kind, item.lowQty, item.units}, {till.shop.owner().id})
                    .ok());
        till.key(Qt::Key_Return);
        QCOMPARE(till.sales(), 0);
        QCOMPARE(toastText(&till.window), u"Harga berubah. Cek totalnya lagi sebelum membayar."_s);
        QVERIFY(till.get<Button>("cart.pay")->isVisible());
        QCOMPARE(till.get<QLabel>("cart.total")->text(), u"Rp127.500"_s);
    }

    void jamMundur_mintaPemilik()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        till.key(Qt::Key_Return);
        till.shop.clock->t = till.shop.clock->t.addSecs(-3600);
        till.screen->refresh();
        till.fill();
        till.key(Qt::Key_F12);
        whenDialog([&](Dialog *d) {
            QVERIFY(visibleTexts(d).join(u'|').contains(u"Jam komputer mundur"_s));
            typeInto(find<QLineEdit>(d, u"owner.pin"_s), u"1234"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        till.key(Qt::Key_Return);
        QTRY_COMPARE(till.sales(), 2);
    }

    void diskonPemilik_tetapBerlakuSetelahGantiKasir()
    {
        Till till;
        till.window.enter(till.shop.owner());
        till.fill();
        whenDialog([&](Dialog *d) {
            find<MoneyEdit>(d, u"disc.value"_s)->setValue(10000);
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        clickOn(till.get<Button>("cart.discount"));
        till.window.enter(till.shop.cashier());
        QCOMPARE(till.screen->cart().discount, 10000);
        till.key(Qt::Key_F12);
        till.key(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
    }

    void gagalMenyimpan_keranjangTetapAda()
    {
        Till till;
        till.fill();
        const auto cart = till.screen->cart();
        QVERIFY(Query(till.shop.context->db(), u"CREATE TRIGGER uji BEFORE INSERT ON payments BEGIN SELECT RAISE(ABORT, 'uji'); END"_s).ok());
        till.key(Qt::Key_F12);
        till.key(Qt::Key_Return);
        QVERIFY(visibleTexts(&till.window).contains(u"Belum tersimpan. Cek ruang disk, lalu coba lagi."_s));
        QCOMPARE(till.screen->cart(), cart);
        QVERIFY(till.get<Button>("pay.finish")->isEnabled());
        QVERIFY(Query(till.shop.context->db(), u"DROP TRIGGER uji"_s).ok());
        till.key(Qt::Key_Return); // dicoba lagi
        QCOMPARE(till.sales(), 1);
    }

    // Kalau simpanannya gagal, keranjangnya hanya ada di layar. Berpindah layar atau berganti pengguna tidak menghapusnya.
    void diskPenuh_keranjangTidakHilang()
    {
        Till till;
        const auto add = [&](const char *key) { till.screen->addUnit(till.shop.id(key), till.shop.item(key).base().id); };
        add("mi");
        QVERIFY(Query(till.shop.context->db(), u"CREATE TEMP TRIGGER penuh BEFORE INSERT ON main.drafts BEGIN SELECT RAISE(ABORT, 'penuh'); END"_s).ok());
        add("minyak");
        QCOMPARE(toastText(&till.window), u"Belum tersimpan. Cek ruang disk, lalu coba lagi."_s);
        till.window.go(Page::History);
        till.window.go(Page::Cashier);
        QCOMPARE(till.screen->cart().lines.size(), 2);
        till.window.lock();
        till.window.enter(till.shop.owner());
        QCOMPARE(till.screen->cart().lines.size(), 2);
        QVERIFY(Query(till.shop.context->db(), u"DROP TRIGGER penuh"_s).ok());
        till.window.go(Page::History);
        till.window.go(Page::Cashier); // disknya sudah lega: disimpan lagi
        const auto saved = till.shop.context->drafts().loadActive();
        QVERIFY(saved.has_value());
        QCOMPARE(saved->lines.size(), 2);
    }

    void barangBermasalah_dijelaskanSaatBayar()
    {
        Till till;
        till.fill();
        QVERIFY(till.shop.context->stock()
                    .correctTo(till.shop.id("mi"), 1000, CorrectionReason::Lost, {}, {}, {till.shop.owner().id})
                    .ok());
        till.key(Qt::Key_F12);
        QCOMPARE(toastText(&till.window), u"Stok Mi goreng instan tinggal 1 pcs."_s);
        QVERIFY(till.get<Button>("cart.pay")->isVisible()); // tetap di keranjang
    }

    void klikRak_saatMembayarKembaliKeKeranjang()
    {
        Till till;
        till.fill();
        till.key(Qt::Key_F12);
        till.screen->addUnit(till.shop.id("korek"), till.shop.item("korek").base().id);
        QVERIFY(till.get<Button>("cart.pay")->isVisible());
        QCOMPARE(till.screen->cart().lines.size(), 8);
    }
};

KS_UI_TEST_MAIN(TstUiPayment)
#include "tst_ui_payment.moc"
