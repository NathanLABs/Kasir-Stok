#include "app/screens/stockscreen.h"
#include "app/ui/rail.h"
#include "app/ui/table.h"
#include "till.h"

#include <QComboBox>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

// Pemilik di layar Stok.
struct Store : Till
{
    Store() : Till(true)
    {
        window.go(Page::Stock);
        stock = window.findChild<StockScreen *>();
        history = get<DataTable>("stock.history");
        choices = get<DataTable>("stock.pick");
    }
    void mode(int index) { clickOn(get<Segmented>("stock.mode")->button(index)); }
    // Seperti orangnya: ketik namanya, lalu Enter.
    void choose(const QString &text)
    {
        typeInto(get<QLineEdit>("stock.search"), text);
        QTest::keyClick(get<QLineEdit>("stock.search"), Qt::Key_Return);
    }
    void unit(int index) { clickOn(get<Segmented>("stock.unit")->button(index)); }
    void type(const char *name, const QString &text) { typeInto(get<QLineEdit>(name), text); }
    void save() { clickOn(get<Button>("stock.save")); }
    QString effect() { return get<QLabel>("stock.effect")->text(); }
    QString error() { return get<QLabel>("stock.error")->isVisible() ? get<QLabel>("stock.error")->text() : QString(); }
    bool says(const QString &text) { return visibleTexts(&window).join(u'\n').contains(text); }

    StockScreen *stock;
    DataTable *history;
    DataTable *choices;
};

} // namespace

class TstUiStock : public QObject
{
    Q_OBJECT
private slots:
    void barangMasuk_duaDus()
    {
        Store store;
        QVERIFY(store.says(u"Pilih barangnya dulu"_s));
        store.choose(u"mi goreng"_s);
        QVERIFY(store.says(u"Mi goreng instan"_s));
        QVERIFY(store.says(u"Stok sekarang 96 pcs"_s));
        QVERIFY(store.get<QtyEdit>("stock.qty")->hasFocus());
        store.unit(1); // dus
        store.type("stock.qty", u"2"_s);
        store.type("stock.cost", u"236000"_s);
        QCOMPARE(store.effect(), u"Stoknya menjadi 176 pcs. Modal rata-rata tetap 2.950 per pcs."_s);
        store.save();
        const auto item = store.shop.item("mi");
        QCOMPARE(item.stockQty, 176'000);
        QCOMPARE(item.averageCost, 2950);
        QCOMPARE(toastText(&store.window), u"Mi goreng instan bertambah 80 pcs. Stoknya sekarang 176 pcs."_s);
        QVERIFY(store.says(u"Pilih barangnya dulu"_s)); // siap untuk barang berikutnya
        QVERIFY(store.get<QLineEdit>("stock.search")->hasFocus());
        QCOMPARE(store.history->textAt(0, 1), u"Mi goreng instan"_s); // langsung tampak di riwayat
        QCOMPARE(store.history->textAt(0, 2), u"+80 pcs"_s);
    }

    void barangMasuk_hargaPerSatuan()
    {
        Store store;
        store.choose(u"mi goreng"_s);
        store.unit(1);
        store.type("stock.qty", u"2"_s);
        auto *per = store.get<Segmented>("stock.costMode");
        QCOMPARE(per->button(0)->label(), u"Semuanya"_s);
        QCOMPARE(per->button(1)->label(), u"Per dus"_s);
        clickOn(per->button(1));
        store.type("stock.cost", u"118000"_s);
        QCOMPARE(store.effect(), u"Total beli Rp236.000. Stoknya menjadi 176 pcs. Modal rata-rata tetap 2.950 per pcs."_s);
        store.save();
        QCOMPARE(store.shop.item("mi").averageCost, 2950);
        QCOMPARE(store.shop.context->stock().history({}, 1).first().value, 236'000);
    }

    void barangMasuk_timbangan()
    {
        Store store;
        store.choose(u"telur"_s);
        QVERIFY(!store.get<Segmented>("stock.unit")->isVisible()); // satuannya cuma satu
        store.type("stock.qty", u"2,5"_s);
        store.type("stock.cost", u"70000"_s);
        store.save();
        QCOMPARE(store.shop.item("telur").stockQty, 15'000);
    }

    void modalBerubah_ditampilkanDulu()
    {
        Store store;
        store.choose(u"mi goreng"_s);
        store.unit(1);
        store.type("stock.qty", u"2"_s);
        QVERIFY(store.effect().isEmpty());
        store.type("stock.cost", u"248000"_s);
        QCOMPARE(store.effect(), u"Stoknya menjadi 176 pcs. Modal rata-rata 2.950 menjadi 3.018 per pcs."_s);
        QCOMPARE(store.shop.item("mi").stockQty, 96'000); // belum disimpan
        QVERIFY(!store.says(u"di bawah modal"_s));
        store.type("stock.cost", u"500000"_s); // modal baru 4.450, harga jualnya 3.500
        QVERIFY(store.says(u"Harga jualnya 3.500, di bawah modal yang baru."_s));
    }

    // Barcode, atau kelebihan satu nol, di harga beli mengubah modal rata-rata untuk seterusnya.
    void hargaBeliJanggal_ditanyaDulu()
    {
        Store store;
        store.scan(store.barcode("mi"));
        store.human(u"2"_s);
        store.press(Qt::Key_Return, u"\r"_s, 120);
        store.Till::type(store.barcode("sabun"), 60); // scanner yang terlalu lambat untuk dikenali
        store.press(Qt::Key_Return, u"\r"_s, 60);
        QCOMPARE(store.shop.item("mi").stockQty, 96'000);
        QCOMPARE(store.error(), u"Harga modal paling besar 999.999.999 per satuan."_s);

        QString asked;
        whenDialog([&](Dialog *dialog) {
            asked = visibleTexts(dialog).join(u'\n');
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return); // Enter berarti Kembali
        });
        store.type("stock.cost", u"59000"_s); // seharusnya 5.900
        store.save();
        QVERIFY2(asked.contains(u"Modalnya 29.500 per pcs, tapi dijual 3.500."_s), qPrintable(asked));
        QCOMPARE(store.shop.item("mi").stockQty, 96'000);
        QVERIFY(store.get<MoneyEdit>("stock.cost")->hasFocus());

        whenDialog([](Dialog *dialog) { clickOn(find<Button>(dialog, u"dialog.action"_s)); }); // memang segitu
        store.save();
        QCOMPARE(store.shop.item("mi").stockQty, 98'000);
        store.choose(u"mi goreng"_s);
        store.type("stock.qty", u"1"_s);
        store.type("stock.cost", u"3500"_s); // sama dengan harga jualnya: tidak ditanya
        store.save();
        QCOMPARE(store.shop.item("mi").stockQty, 99'000);
    }

    void koreksiModalJanggal_ditanyaDulu()
    {
        Store store;
        const auto saved = store.shop.context->catalog().saveItem(
            {{}, u"Kecap"_s, store.shop.item("sabun").categoryId, SellKind::Count, 0, {ItemUnit{0, u"botol"_s, 1000, true, 9000, {}}}},
            store.shop.context->actor());
        QVERIFY(saved.ok());
        store.mode(1);
        store.choose(u"kecap"_s);
        store.type("stock.actual", u"5"_s);
        store.type("stock.unitCost", u"75000"_s); // seharusnya 7.500
        whenDialog([](Dialog *dialog) { clickOn(dialog->back()); });
        store.save();
        QCOMPARE(store.shop.context->catalog().item(saved.value())->stockQty, 0);
        QVERIFY(store.get<MoneyEdit>("stock.unitCost")->hasFocus());
    }

    void barangMasuk_isianSalah()
    {
        Store store;
        store.choose(u"mi goreng"_s);
        store.save();
        QCOMPARE(store.error(), u"Banyaknya belum benar."_s);
        QVERIFY(store.get<QtyEdit>("stock.qty")->hasFocus());
        store.type("stock.qty", u"2"_s);
        QVERIFY(store.error().isEmpty());
        store.save();
        QCOMPARE(store.error(), u"Isi harga modalnya dulu."_s);
        QVERIFY(store.get<MoneyEdit>("stock.cost")->hasFocus());
        store.type("stock.cost", u"0"_s); // bonus dari sales memang gratis
        store.save();
        QCOMPARE(store.shop.item("mi").stockQty, 98'000);
    }

    void koreksi_menghitungSelisih()
    {
        Store store;
        store.mode(1);
        store.choose(u"mi goreng"_s);
        QVERIFY(store.says(u"Catatan aplikasi 96 pcs"_s));
        store.type("stock.actual", u"99"_s);
        QCOMPARE(store.effect(), u"Bertambah 3 pcs"_s);
        store.type("stock.actual", u"96"_s);
        QCOMPARE(store.effect(), u"Sama dengan catatan"_s);
        store.save();
        QCOMPARE(store.error(), u"Jumlahnya sama dengan catatan. Tidak ada yang diubah."_s);
        store.type("stock.actual", u"90"_s);
        QCOMPARE(store.effect(), u"Berkurang 6 pcs"_s);
        store.get<QComboBox>("stock.reason")->setCurrentIndex(0); // Rusak
        store.save();
        QCOMPARE(store.shop.item("mi").stockQty, 90'000);
        QCOMPARE(toastText(&store.window), u"Stok Mi goreng instan sekarang 90 pcs."_s);
        QCOMPARE(store.history->textAt(0, 2), u"\u22126 pcs"_s);
        QCOMPARE(store.history->textAt(0, 4), u"Koreksi: Rusak"_s);
    }

    void koreksi_menjadiNol()
    {
        Store store;
        store.mode(1);
        store.choose(u"telur"_s);
        store.type("stock.actual", u"0"_s);
        QCOMPARE(store.effect(), u"Berkurang 12,5 kg"_s);
        store.save(); // semuanya pecah
        QCOMPARE(store.shop.item("telur").stockQty, 0);
        QCOMPARE(toastText(&store.window), u"Stok Telur ayam sekarang 0 kg."_s);
        store.mode(0); // barang masuk sebanyak nol tetap tidak masuk akal
        store.choose(u"telur"_s);
        store.type("stock.qty", u"0"_s);
        store.type("stock.cost", u"1000"_s);
        store.save();
        QCOMPARE(store.error(), u"Banyaknya belum benar."_s);
    }

    void koreksi_lainnyaWajibCatatan()
    {
        Store store;
        store.mode(1);
        store.choose(u"mi goreng"_s);
        store.type("stock.actual", u"90"_s);
        store.get<QComboBox>("stock.reason")->setCurrentIndex(5);
        store.save();
        QCOMPARE(store.error(), u"Tulis alasannya."_s);
        QVERIFY(store.get<QLineEdit>("stock.note")->hasFocus());
        store.type("stock.note", u"Untuk tetangga"_s);
        store.save();
        QCOMPARE(store.shop.item("mi").stockQty, 90'000);
        QCOMPARE(store.history->textAt(0, 4), u"Koreksi: Untuk tetangga"_s);
    }

    void koreksi_belumPernahPunyaModal()
    {
        Store store;
        const auto saved = store.shop.context->catalog().saveItem(
            {{}, u"Kecap"_s, store.shop.item("sabun").categoryId, SellKind::Count, 0, {ItemUnit{0, u"botol"_s, 1000, true, 9000, {}}}},
            store.shop.context->actor());
        QVERIFY(saved.ok());
        store.mode(1);
        store.choose(u"kecap"_s);
        QVERIFY(store.get<MoneyEdit>("stock.unitCost")->isVisible());
        store.type("stock.actual", u"5"_s);
        store.save();
        QCOMPARE(store.error(), u"Isi harga modalnya dulu."_s);
        store.type("stock.unitCost", u"7500"_s);
        store.save();
        QCOMPARE(store.shop.context->catalog().item(saved.value())->averageCost, 7500);
        store.choose(u"mi goreng"_s);
        QVERIFY(!store.get<MoneyEdit>("stock.unitCost")->isVisible()); // memakai modal rata-ratanya
    }

    void scan_memilihBarang()
    {
        Store store;
        store.scan(store.barcode("mi", 1)); // barcode dus: satuannya langsung dus
        QVERIFY(store.says(u"Stok sekarang 96 pcs"_s));
        QCOMPARE(store.get<Segmented>("stock.unit")->current(), 1);
        QVERIFY(store.get<QtyEdit>("stock.qty")->hasFocus());
        store.scan(u"8991234567890"_s);
        QCOMPARE(toastText(&store.window), u"Barcode 8991234567890 belum terdaftar. Tambah barangnya lewat menu Barang."_s);
        QVERIFY(store.says(u"Stok sekarang 96 pcs"_s));
    }

    void isianBelumDisimpan_ditanya()
    {
        Store store;
        store.choose(u"mi goreng"_s);
        store.type("stock.qty", u"5"_s);
        whenDialog([](Dialog *dialog) {
            QVERIFY(visibleTexts(dialog).contains(u"Perubahan belum disimpan"_s));
            clickOn(dialog->back());
        });
        store.scan(store.barcode("sabun"));
        QVERIFY(store.says(u"Stok sekarang 96 pcs"_s));
        whenDialog([](Dialog *dialog) { clickOn(find<Button>(dialog, u"unsaved.discard"_s)); });
        store.window.go(Page::Cashier);
        QCOMPARE(store.window.current(), Page::Cashier);
        QCOMPARE(store.shop.item("mi").stockQty, 96'000);
    }

    // Memilih Kembali berarti tetap di barang yang sedang diisi. Barang yang tadi diklik tidak tersorot, dan bisa diklik lagi.
    void batalPindahBarang_masihBisaDipilih()
    {
        Store store;
        store.choose(u"sabun"_s);
        store.type("stock.qty", u"5"_s);
        typeInto(store.get<QLineEdit>("stock.search"), u"minyak"_s);
        const auto first = [&] { return store.choices->viewport()->mapToGlobal(store.choices->visualRect(store.choices->model()->index(0, 0)).center()); };
        whenDialog([](Dialog *dialog) { clickOn(dialog->back()); });
        clickAt(first());
        QVERIFY(store.says(u"Stok sekarang 22 pcs"_s));
        QVERIFY(store.choices->selectionModel()->selectedRows().isEmpty());
        store.get<QLineEdit>("stock.qty")->clear();
        clickAt(first());
        QVERIFY(store.says(u"Stok sekarang 18 pcs"_s));
    }

    void cari_pilihDenganPanahDanEnter()
    {
        Store store;
        typeInto(store.get<QLineEdit>("stock.search"), u"go"_s);
        QTest::keyClick(store.get<QLineEdit>("stock.search"), Qt::Key_Tab);
        QVERIFY(store.choices->hasFocus());
        QTest::keyClick(store.choices, Qt::Key_Down);
        QTest::keyClick(store.choices, Qt::Key_Down);
        QVERIFY(store.choices->isVisible());
        QTest::keyClick(store.choices, Qt::Key_Return);
        QVERIFY(store.says(u"Stok sekarang 18 pcs"_s)); // Minyak goreng, yang kedua
        QVERIFY(store.get<QtyEdit>("stock.qty")->hasFocus());
    }

    void cari_daftarBarangMuncul()
    {
        Store store;
        QVERIFY(store.history->isVisible());
        typeInto(store.get<QLineEdit>("stock.search"), u"go"_s);
        QVERIFY(store.choices->isVisible());
        QVERIFY(!store.history->isVisible());
        QStringList names;
        for (int i = 0; i < store.choices->rowCount(); ++i)
            names << store.choices->textAt(i, 0);
        QCOMPARE(names, (QStringList{u"Mi goreng instan"_s, u"Minyak goreng 1 L"_s}));
        QTest::mouseClick(store.choices->viewport(), Qt::LeftButton, {}, store.choices->visualRect(store.choices->model()->index(1, 0)).center());
        QVERIFY(store.says(u"Stok sekarang 18 pcs"_s));
        QVERIFY(store.history->isVisible());
        QVERIFY(store.get<QLineEdit>("stock.search")->text().isEmpty());
        typeInto(store.get<QLineEdit>("stock.search"), u"rokok"_s);
        QVERIFY(store.says(u"Tidak ada barang yang cocok"_s));
    }

    void riwayat_lengkap()
    {
        Store store;
        store.shop.context->user = store.shop.cashier();
        store.shop.clock->t = QDateTime({2026, 12, 23}, {14, 7});
        Cart cart = Cart::fresh();
        cart.lines << CartLine{store.shop.id("mi"), store.shop.item("mi").base().id, 5000};
        QVERIFY(store.shop.context->sales().finalize(cart, {PayMethod::Cash, 17'500}, {17'500}, store.shop.context->actor()).ok());
        const auto sale = store.shop.context->sales().list(u"2026-12-23"_s).first().id;
        store.shop.clock->t = QDateTime({2026, 12, 24}, {9, 0});
        QVERIFY(store.shop.context->sales().voidSale(sale, VoidReason::WrongItem, {}, PayMethod::Cash,
                                                     {store.shop.cashier().id, store.shop.owner().id}).ok());
        store.shop.context->user = store.shop.owner();
        store.window.go(Page::Stock);
        store.mode(2);
        QVERIFY(!store.get<QWidget>("stock.sheet")->isVisible()); // seluruh lebar untuk tabelnya
        const auto row = [&](int i) {
            QStringList cells;
            for (int c = 0; c < 6; ++c)
                cells << store.history->textAt(i, c);
            return cells;
        };
        QCOMPARE(row(0), (QStringList{u"09.00"_s, u"Mi goreng instan"_s, u"+5 pcs"_s, u"96"_s, u"Struk 0001 dibatalkan"_s, u"Rina, izin Bu Siti"_s}));
        QCOMPARE(row(1), (QStringList{u"23/12 14.07"_s, u"Mi goreng instan"_s, u"\u22125 pcs"_s, u"91"_s, u"Struk 0001"_s, u"Rina"_s}));
        QCOMPARE(store.history->textAt(2, 4), u"Barang masuk"_s);

        typeInto(store.get<QLineEdit>("stock.search"), u"telur"_s);
        QCOMPARE(store.history->rowCount(), 1);
        QCOMPARE(store.history->textAt(0, 1), u"Telur ayam"_s);
        store.scan(store.barcode("mi")); // menyaring riwayat barang itu
        QCOMPARE(store.history->rowCount(), 3);
        typeInto(store.get<QLineEdit>("stock.search"), u"rokok"_s);
        QVERIFY(store.says(u"Belum ada perubahan stok yang cocok"_s));
    }

    void riwayat_panjang_dimuatBertahap()
    {
        Store store;
        for (int i = 0; i < 230; ++i)
            QVERIFY(store.shop.context->stock().receive(store.shop.id("sabun"), store.shop.item("sabun").base().id, 1000, 3700, store.shop.context->actor()).ok());
        store.mode(2);
        QCOMPARE(store.history->rowCount(), 200);
        store.history->scrollToBottom();
        QTRY_COMPARE(store.history->rowCount(), 255); // 24 barang masuk, 1 koreksi es, 230 di atas
        store.history->scrollToBottom();
        QTest::qWait(20);
        QCOMPARE(store.history->rowCount(), 255);
    }

    void angkaMenipis_ikutBerubah()
    {
        Store store;
        auto *rail = store.window.findChild<Rail *>();
        QCOMPARE(rail->badge(Page::Items), 3);
        store.choose(u"wafer"_s);
        store.type("stock.qty", u"50"_s);
        store.type("stock.cost", u"80000"_s);
        store.save();
        QCOMPARE(rail->badge(Page::Items), 2);
    }
};

KS_UI_TEST_MAIN(TstUiStock)
#include "tst_ui_stock.moc"
