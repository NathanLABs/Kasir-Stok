#include "app/screens/cartpanel.h"
#include "app/screens/cashier.h"
#include "app/screens/rack.h"
#include "app/ui/controls.h"
#include "uisupport.h"

#include <QElapsedTimer>
#include <QScrollArea>
#include <QScrollBar>
#include <QSignalSpy>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

// Layar Kasir yang terbuka. Awalnya Rina yang bertugas.
struct Till
{
    explicit Till(const QSize &size = {1262, 688}) : screen(*shop.context)
    {
        shop.context->user = shop.cashier();
        screen.resize(size);
        screen.show();
        screen.refresh();
        rack = find<RackView>(&screen, u"cashier.rack"_s);
    }

    void tile(const char *key)
    {
        const auto rect = rack->tileRect(shop.id(key));
        if (rect.isNull())
            qFatal("%s tidak ada di rak", key);
        QTest::mouseClick(rack->viewport(), Qt::LeftButton, {}, rect.center());
    }
    void search(const QString &text) { typeInto(find<QLineEdit>(&screen, u"cashier.search"_s), text); }
    QString total() { return find<QLabel>(&screen, u"cart.total"_s)->text(); }
    Button *button(const char *name) { return find<Button>(&screen, QString::fromLatin1(name)); }
    QStringList names()
    {
        QStringList list;
        for (const auto &item : rack->items())
            list << item.name;
        return list;
    }

    UiShop shop;
    CashierScreen screen;
    RackView *rack;
};

} // namespace

class TstUiCashier : public QObject
{
    Q_OBJECT
private slots:
    void klikBarang_masukKeranjang()
    {
        Till till;
        till.tile("mi");
        till.tile("mi");
        QCOMPARE(till.screen.cart().lines.size(), 1);
        QCOMPARE(till.screen.cart().lines[0].qty, 2000);
        QCOMPARE(till.total(), u"Rp7.000"_s);
        till.tile("minyak");
        QCOMPARE(till.screen.cart().lines.size(), 2);
        QVERIFY(visibleTexts(&till.screen).contains(u"Total, 2 barang"_s));
    }

    void rak_kolomMenyesuaikan()
    {
        Till wide({1366 - 104, 688});
        QCOMPARE(wide.rack->columns(), 4);
        Till narrow({1280 - 104, 680});
        QCOMPARE(narrow.rack->columns(), 3);
        // Kotaknya tidak saling menimpa dan tidak keluar dari rak.
        QRect previous;
        for (const auto &item : wide.rack->items()) {
            const auto rect = wide.rack->tileRect(item.id);
            QVERIFY(rect.left() >= 0 && rect.right() < wide.rack->viewport()->width());
            QVERIFY(!rect.intersects(previous));
            previous = rect;
        }
    }

    void rak_kolomSetelahJendelaDiperbesar()
    {
        Till till({1280 - 104, 680}); // tiga kolom dan ada penggulung
        till.screen.resize(1366 - 104, 688);
        QCoreApplication::processEvents();
        QCOMPARE(till.rack->columns(), 4);
        QVERIFY(!till.rack->verticalScrollBar()->isVisible()); // 16 barang muat tanpa menggulung
    }

    void daftar_latarnyaTembusPandang()
    {
        Till till;
        till.tile("mi");
        const auto *rows = find<QScrollArea>(&till.screen, u"cart.rows"_s);
        QVERIFY(!rows->viewport()->autoFillBackground());
        QVERIFY(!rows->widget()->autoFillBackground());
    }

    void rak_susunannyaTetapSelamaJualan()
    {
        Till till;
        const auto before = till.names();
        for (int i = 0; i < 3; ++i) { // kerupuk mendadak laris
            Cart cart = Cart::fresh();
            cart.lines << CartLine{till.shop.id("kerupuk"), till.shop.item("kerupuk").base().id, 1000};
            QVERIFY(till.shop.context->sales().finalize(cart, {PayMethod::Cash, 1000}, {1000}, till.shop.context->actor()).ok());
        }
        till.search(u"telur"_s);
        till.search({});
        QCOMPARE(till.names(), before); // kotaknya tidak berpindah di tengah jualan
        const auto kerupuk = till.shop.id("kerupuk");
        const auto shown = std::find_if(till.rack->items().begin(), till.rack->items().end(), [&](const Item &i) { return i.id == kerupuk; });
        QCOMPARE(shown->stockQty, 37'000); // tetapi stoknya terbaru
        till.screen.refresh();
        QCOMPARE(till.names().first(), u"Kerupuk"_s); // urutannya dihitung lagi waktu layarnya dibuka
    }

    void rak_urutanDanKategori()
    {
        Till till;
        QCOMPARE(till.names().size(), 16);
        QCOMPARE(till.names().first(), u"Beras ramos"_s); // toko baru: tanpa barcode dulu, lalu urut nama
        clickOn(till.button("category.2"));
        QCOMPARE(till.names(), (QStringList{u"Air mineral 600 ml"_s, u"Galon isi ulang"_s, u"Kopi hitam sachet"_s,
                                            u"Susu kental sachet"_s, u"Teh botol 350 ml"_s}));
        clickOn(till.button("category.often"));
        QCOMPARE(till.names().size(), 16);
    }

    void cari_menyaringDanEnterMenambah()
    {
        Till till;
        till.search(u"teh"_s);
        QCOMPARE(till.names(), QStringList{u"Teh botol 350 ml"_s});
        QTest::keyClick(find<QLineEdit>(&till.screen, u"cashier.search"_s), Qt::Key_Return);
        QCOMPARE(till.screen.cart().lines.size(), 1);
        QCOMPARE(find<QLineEdit>(&till.screen, u"cashier.search"_s)->text(), QString()); // siap untuk barang berikutnya
        QCOMPARE(till.names().size(), 16);
        till.search(u"8990000001280"_s); // barcode yang diketik
        QTest::keyClick(find<QLineEdit>(&till.screen, u"cashier.search"_s), Qt::Key_Return);
        QCOMPARE(till.screen.cart().lines.last().itemId, till.shop.id("mi"));
        till.search(u"tidak ada"_s);
        QVERIFY(till.names().isEmpty());
        QTest::keyClick(find<QLineEdit>(&till.screen, u"cashier.search"_s), Qt::Key_Return);
        QCOMPARE(till.screen.cart().lines.size(), 2);
    }

    void rak_denganKeyboard()
    {
        Till till;
        till.rack->setFocus();
        QTest::keyClick(till.rack, Qt::Key_Right);
        QTest::keyClick(till.rack, Qt::Key_Down);
        QTest::keyClick(till.rack, Qt::Key_Down);
        const auto chosen = till.rack->items()[9]; // baris ketiga, kolom kedua: Garam halus
        QCOMPARE(till.rack->accessibleDescription(), chosen.name);
        QTest::keyClick(till.rack, Qt::Key_Return);
        QCOMPARE(till.screen.cart().lines.last().itemId, chosen.id);
    }

    void timbangan_mintaBerat()
    {
        Till till;
        whenDialog([&](Dialog *d) {
            QVERIFY(visibleTexts(d).contains(u"Telur ayam, berapa kg?"_s));
            typeInto(find<QtyEdit>(d, u"qty.value"_s), u"0.5"_s);
            QCOMPARE(find<QLabel>(d, u"qty.sum"_s)->text(), u"0,5 kg × 30.000 = Rp15.000"_s);
            QTest::keyClick(find<QtyEdit>(d, u"qty.value"_s), Qt::Key_Return);
        });
        till.tile("telur");
        QCOMPARE(till.screen.cart().lines[0].qty, 500);
        whenDialog([&](Dialog *d) { // diklik lagi: mengubah berat, bukan menambah
            QCOMPARE(find<QtyEdit>(d, u"qty.value"_s)->text(), u"0,5"_s);
            clickOn(find<Button>(d, u"qty.quick.2"_s)); // 1 kg
            QCOMPARE(find<QtyEdit>(d, u"qty.value"_s)->value(), std::optional<Milli>(1000));
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        till.tile("telur");
        QCOMPARE(till.screen.cart().lines.size(), 1);
        QCOMPARE(till.screen.cart().lines[0].qty, 1000);
    }

    // Dialognya tertutup pada klik pertama; klik kedua tidak boleh mengenai kotak barang di belakangnya.
    void klikDuaKaliDiDialog_tidakTembusKeRak()
    {
        const HumanClicks clicks;
        Till till;
        QVERIFY(QTest::qWaitForWindowActive(&till.screen));
        QPoint where;
        whenDialog([&](Dialog *d) {
            QTest::keyClicks(find<QtyEdit>(d, u"qty.value"_s), u"0,5"_s);
            auto *action = find<Button>(d, u"dialog.action"_s);
            // Pilih bagian tombol yang di belakangnya memang ada kotak barang.
            for (int x = 10; x < action->width() && where.isNull(); x += 10) {
                const auto global = action->mapToGlobal(QPoint(x, action->height() / 2));
                const auto behind = till.rack->viewport()->mapFromGlobal(global);
                for (const auto &item : till.rack->items()) {
                    if (item.kind == SellKind::Count && item.stockQty > 0 && till.rack->tileRect(item.id).contains(behind))
                        where = global;
                }
            }
            QVERIFY(!where.isNull());
            QTest::mouseClick(d->windowHandle(), Qt::LeftButton, {}, d->mapFromGlobal(where));
            QTest::mouseClick(till.screen.windowHandle(), Qt::LeftButton, {}, till.screen.mapFromGlobal(where));
        });
        till.tile("telur");
        QCOMPARE(till.screen.cart().lines.size(), 1);
        clicks.wait();
        QTest::mouseClick(till.screen.windowHandle(), Qt::LeftButton, {}, till.screen.mapFromGlobal(where));
        QCOMPARE(till.screen.cart().lines.size(), 2); // tempatnya memang kotak barang
    }

    void timbangan_melebihiStok()
    {
        Till till;
        whenDialog([&](Dialog *d) {
            typeInto(find<QtyEdit>(d, u"qty.value"_s), u"13"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
            QCOMPARE(d->error(), u"Stok Telur ayam tinggal 12,5 kg."_s);
            typeInto(find<QtyEdit>(d, u"qty.value"_s), u"abc"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
            QCOMPARE(d->error(), u"Banyaknya belum benar."_s);
            clickOn(d->back());
        });
        till.tile("telur");
        QVERIFY(till.screen.cart().lines.isEmpty());
    }

    void stokHabisDiTengah_pesan()
    {
        Till till;
        for (int i = 0; i < 4; ++i)
            till.tile("air");
        QCOMPARE(toastText(&till.screen), QString());
        till.tile("air");
        QCOMPARE(toastText(&till.screen), u"Stok Air mineral 600 ml tinggal 4 botol."_s);
        QCOMPARE(till.screen.cart().lines[0].qty, 4000);
    }

    void tambahKurang_diBaris()
    {
        Till till;
        till.tile("mi");
        till.tile("minyak");
        clickOn(till.button("cart.plus.0"));
        QCOMPARE(till.screen.cart().lines[0].qty, 2000);
        clickOn(till.button("cart.minus.0"));
        clickOn(till.button("cart.minus.0")); // dari 1 ke 0 menghapus baris
        QCOMPARE(till.screen.cart().lines.size(), 1);
        QCOMPARE(till.screen.cart().lines[0].itemId, till.shop.id("minyak"));
    }

    // Baris berikutnya naik ke bawah kursor begitu barisnya habis.
    void kurangSampaiHabis_barisBerikutnyaTetap()
    {
        const HumanClicks clicks;
        Till till;
        QVERIFY(QTest::qWaitForWindowActive(&till.screen));
        for (const char *key : {"mi", "mi", "minyak", "minyak"})
            till.tile(key);
        const auto where = middleOf(till.button("cart.minus.0"));
        for (int i = 0; i < 4; ++i)
            clickAt(where);
        QCOMPARE(till.screen.cart().lines.size(), 1);
        QCOMPARE(till.screen.cart().lines[0].itemId, till.shop.id("minyak"));
        QCOMPARE(till.screen.cart().lines[0].qty, 2000);
        clicks.wait();
        clickAt(where); // yang ini disengaja
        QCOMPARE(till.screen.cart().lines[0].qty, 1000);

        till.tile("mi");
        auto *minus = till.button("cart.minus.0"); // dengan keyboard pun Enter berikutnya tidak mengenai barang lain
        minus->setFocus(Qt::TabFocusReason);
        QTest::keyClick(minus, Qt::Key_Return);
        QCOMPARE(till.screen.cart().lines.size(), 1);
        QVERIFY(find<QLineEdit>(&till.screen, u"cashier.search"_s)->hasFocus());
    }

    // Kotak yang diklik bukan kotak pertama, dan Enter sesudahnya tidak boleh menambah kotak pertama.
    // Pembelinya batal, dan kasir mengosongkan keranjang dengan terus mengklik tombol kurang di baris teratas.
    void kurangDiklikTerus_keranjangnyaKosong()
    {
        const HumanClicks clicks;
        Till till;
        QVERIFY(QTest::qWaitForWindowActive(&till.screen));
        for (const char *key : {"mi", "minyak", "kerupuk"})
            QVERIFY(till.screen.addUnit(till.shop.id(key), till.shop.item(key).base().id));
        const auto where = middleOf(till.button("cart.minus.0"));
        QElapsedTimer steady;
        steady.start();
        while (!till.screen.cart().lines.isEmpty() && steady.elapsed() < 4000) {
            clickAt(where);
            QTest::qWait(180);
        }
        QCOMPARE(till.screen.cart().lines.size(), 0);
    }

    void klikRak_enterTidakMenambahBarangLain()
    {
        Till till;
        QVERIFY(QTest::qWaitForWindowActive(&till.screen));
        const auto press = [](bool repeated = false) {
            QKeyEvent event(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, u"\r"_s, repeated);
            QCoreApplication::sendEvent(QApplication::focusWidget(), &event);
        };
        const auto &items = till.rack->items();
        const auto other = std::find_if(items.begin() + 1, items.end(), [](const Item &i) { return i.kind == SellKind::Count && i.stockQty > 1000; });
        QVERIFY(other != items.end());
        clickAt(till.rack->viewport()->mapToGlobal(till.rack->tileRect(other->id).center()));
        QCOMPARE(till.screen.cart().lines.size(), 1);
        QCOMPARE(till.screen.cart().lines[0].itemId, other->id);
        press();
        QCOMPARE(till.screen.cart().lines.size(), 1);
        QCOMPARE(till.screen.cart().lines[0].qty, 1000);

        till.search(u"mi goreng"_s);
        till.rack->setFocus(Qt::TabFocusReason); // rak yang dicapai lewat Tab tetap bisa dipakai
        press();
        QCOMPARE(till.screen.cart().lines.size(), 2);
        press(true); // Enter yang ditahan
        QCOMPARE(till.screen.cart().lines.last().qty, 1000);
        QVERIFY(till.rack->hasFocus());
    }

    // Barang diklik dari hasil pencarian. Ketikan berikutnya mencari barang lain, dan Enter tidak menambah apa pun.
    void klikHasilPencarian_pencariannyaSelesai()
    {
        Till till;
        QVERIFY(QTest::qWaitForWindowActive(&till.screen));
        auto *search = find<QLineEdit>(&till.screen, u"cashier.search"_s);
        till.search(u"minyak"_s);
        till.tile("minyak");
        QCOMPARE(till.screen.cart().lines.size(), 1);
        till.tile("minyak"); // hasilnya masih tampil, jadi bisa diklik lagi
        QCOMPARE(till.screen.cart().lines[0].qty, 2000);
        QVERIFY(search->hasFocus());
        QTest::keyClick(search, Qt::Key_Return);
        QCOMPARE(till.screen.cart().lines[0].qty, 2000);
        QCOMPARE(search->text(), QString());

        till.search(u"minyak"_s);
        till.tile("minyak");
        QTest::keyClicks(search, u"teh"_s);
        QCOMPARE(search->text(), u"teh"_s);
        QTest::keyClick(search, Qt::Key_Return);
        QCOMPARE(till.screen.cart().lines.last().itemId, till.shop.id("teh"));
    }

    // Keterangan yang panjang di satu baris tidak boleh menggeser harga semua baris keluar dari layar.
    void keteranganPanjang_hargaTetapTerlihat()
    {
        for (const auto &code : {u"id"_s, u"en"_s}) {
            LanguageManager language;
            language.set(code);
            Till till;
            const Actor owner{till.shop.owner().id};
            auto &catalog = till.shop.context->catalog();
            const ItemDraft draft{{}, u"INDOMIE_GORENG_RENDANG_85GR_KEMASAN_BARU"_s, till.shop.item("mi").categoryId, SellKind::Count, 0,
                                  {{0, u"dus isi 40 bungkus"_s, 1000, true, 128'000, {}}}};
            const auto id = catalog.saveItem(draft, owner).value();
            QVERIFY(till.shop.context->stock().receive(id, catalog.item(id)->base().id, 10'000, 500'000, owner).ok());
            for (const char *key : {"minyak", "mi", "sabun", "kopi", "teh", "kerupuk", "susu", "deterjen", "korek"})
                QVERIFY(till.screen.addUnit(till.shop.id(key), till.shop.item(key).base().id));
            QVERIFY(till.screen.addUnit(id, catalog.item(id)->base().id));
            const auto *row = find<QLabel>(&till.screen, u"cart.amount.9"_s)->parentWidget();
            QCOMPARE(seenPercent(row), 100);
            QCOMPARE(row->visibleRegion().boundingRect().height(), row->height()); // baris terakhir digulir sampai terlihat utuh
            QVERIFY(catalog.setArchived(till.shop.id("minyak"), true, owner).ok());
            till.screen.refresh();
            find<QScrollArea>(&till.screen, u"cart.rows"_s)->verticalScrollBar()->setValue(0);
            for (int i = 0; i < 4; ++i) {
                const auto *amount = find<QLabel>(&till.screen, u"cart.amount.%1"_s.arg(i));
                QCOMPARE(seenPercent(amount), 100);
                QCOMPARE(seenPercent(find<Button>(&till.screen, u"cart.plus.%1"_s.arg(i))), 100);
            }
            language.set(u"id"_s);
        }
    }

    void ditahan_namaPanjang_tombolnyaTetapAda()
    {
        Till till;
        till.tile("mi");
        for (const auto &label : {u"Bapak Haji Muhammad Syamsuddin RT 04 RW2"_s, u"BuAniYangRumahnyaDiDepanMasjidBesarSekal"_s}) {
            auto cart = till.screen.cart();
            cart.token = Cart::fresh().token;
            QVERIFY(till.shop.context->drafts().hold(cart, label).ok());
        }
        whenDialog([](Dialog *dialog) {
            for (const auto &name : {u"held.open.0"_s, u"held.discard.0"_s, u"held.open.1"_s, u"held.discard.1"_s})
                QCOMPARE(seenPercent(find<Button>(dialog, name)), 100);
            dialog->reject();
        });
        clickOn(till.button("cart.held"));
    }

    // Klik kedua di Buang jatuh ke tombol merah di pertanyaan yang baru terbuka.
    void buangYangDitahan_klikDuaKali_tetapDitanya()
    {
        const HumanClicks clicks;
        Till till;
        QVERIFY(QTest::qWaitForWindowActive(&till.screen));
        till.tile("mi");
        for (int i = 0; i < 2; ++i) {
            auto cart = till.screen.cart();
            cart.token = Cart::fresh().token;
            QVERIFY(till.shop.context->drafts().hold(cart, u"Pembeli %1"_s.arg(i)).ok());
        }
        const auto held = [&] { return int(till.shop.context->drafts().held().size()); };
        bool underneath = false;
        whenDialog([&](Dialog *list) {
            const auto where = middleOf(find<Button>(list, u"held.discard.1"_s));
            whenDialog([&](Dialog *question) {
                auto *action = find<Button>(question, u"dialog.action"_s);
                underneath = QRect(action->mapToGlobal(QPoint(0, 0)), action->size()).contains(where);
                clickAt(where);
                QVERIFY(question->isVisible());
                clicks.wait();
                clickAt(where); // yang ini disengaja
            });
            clickAt(where);
            QCOMPARE(held(), 1);
            list->reject();
        });
        clickOn(till.button("cart.held"));
        QVERIFY(underneath); // tempatnya memang sama
    }

    void pilihDus_diDialogBanyaknya()
    {
        Till till;
        till.tile("mi");
        whenDialog([&](Dialog *d) {
            find<Segmented>(d, u"qty.unit"_s)->button(1)->click();
            typeInto(find<QtyEdit>(d, u"qty.value"_s), u"1"_s);
            QCOMPARE(find<QLabel>(d, u"qty.sum"_s)->text(), u"1 dus × 128.000 = Rp128.000"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        clickOn(till.button("cart.qty.0"));
        QCOMPARE(till.screen.cart().lines.size(), 1);
        QCOMPARE(till.total(), u"Rp128.000"_s);
        QVERIFY(visibleTexts(&till.screen).contains(u"128.000 per dus"_s));
        till.tile("mi"); // satuan dasar menjadi baris tersendiri
        QCOMPARE(till.screen.cart().lines.size(), 2);
    }

    void barangHabis_denganPin()
    {
        Till till;
        whenDialog([&](Dialog *d) {
            typeInto(find<QtyEdit>(d, u"zero.qty"_s), u"20"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
            QVERIFY(!d->error().isEmpty()); // tanpa PIN
            typeInto(find<QLineEdit>(d, u"zero.pin"_s), u"0000"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
            QCOMPARE(d->error(), u"PIN salah. Sisa 4 percobaan."_s);
            typeInto(find<QLineEdit>(d, u"zero.pin"_s), u"1234"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        till.tile("es");
        QCOMPARE(till.shop.item("es").stockQty, 20000);
        QCOMPARE(till.screen.cart().lines.size(), 1);
        const auto move = till.shop.context->stock().history({till.shop.id("es")}).first();
        QCOMPARE(move.userName, u"Rina"_s);
        QCOMPARE(move.approvedByName, u"Bu Siti"_s);
        QCOMPARE(move.kind, MoveKind::Correction);
    }

    void barangHabis_belumPernahPunyaModal()
    {
        Till till;
        till.shop.context->user = till.shop.owner();
        ItemDraft draft{{}, u"Kapas"_s, till.shop.context->catalog().categories().first().id, SellKind::Count, 0,
                        {{0, u"pcs"_s, 1000, true, 1000, {}}}};
        const auto id = till.shop.context->catalog().saveItem(draft, till.shop.context->actor()).value();
        till.shop.ids.insert(u"kapas"_s, id);
        till.search(u"kapas"_s);
        whenDialog([&](Dialog *d) {
            QVERIFY(!d->findChild<QLineEdit *>(u"zero.pin"_s)); // Pemilik tidak dimintai PIN
            typeInto(find<QtyEdit>(d, u"zero.qty"_s), u"5"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
            QCOMPARE(d->error(), u"Isi harga modalnya dulu."_s);
            typeInto(find<MoneyEdit>(d, u"zero.cost"_s), u"700"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        till.tile("kapas");
        QCOMPARE(till.shop.item("kapas").averageCost, 700);
    }

    void barangHabis_modalJanggal_ditanya()
    {
        Till till;
        till.shop.context->user = till.shop.owner();
        ItemDraft draft{{}, u"Kapas"_s, till.shop.context->catalog().categories().first().id, SellKind::Count, 0,
                        {{0, u"pcs"_s, 1000, true, 1000, {}}}};
        const auto id = till.shop.context->catalog().saveItem(draft, till.shop.context->actor()).value();
        till.shop.ids.insert(u"kapas"_s, id);
        till.search(u"kapas"_s);
        whenDialog([&](Dialog *d) {
            typeInto(find<QtyEdit>(d, u"zero.qty"_s), u"5"_s);
            typeInto(find<MoneyEdit>(d, u"zero.cost"_s), u"7000"_s); // seharusnya 700
            whenDialog([](Dialog *asked) { clickOn(asked->back()); });
            clickOn(find<Button>(d, u"dialog.action"_s));
            QVERIFY(d->isVisible());
            QCOMPARE(till.shop.item("kapas").stockQty, 0);
            typeInto(find<MoneyEdit>(d, u"zero.cost"_s), u"700"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        till.tile("kapas");
        QCOMPARE(till.shop.item("kapas").averageCost, 700);
    }

    void diskonDiAtasBatas_mintaPin()
    {
        Till till;
        till.tile("minyak");
        QVERIFY(visibleTexts(&till.screen).contains(u"Belum ada"_s));
        whenDialog([&](Dialog *d) {
            auto *pin = find<QLineEdit>(d, u"disc.pin"_s);
            typeInto(find<MoneyEdit>(d, u"disc.value"_s), u"5000"_s);
            QVERIFY(!pin->isVisible());
            typeInto(find<MoneyEdit>(d, u"disc.value"_s), u"10000"_s);
            QVERIFY(pin->isVisible());
            clickOn(find<Button>(d, u"dialog.action"_s));
            QCOMPARE(d->error(), u"PIN harus 4 sampai 6 angka."_s);
            typeInto(pin, u"1234"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        clickOn(till.button("cart.discount"));
        QCOMPARE(till.screen.cart().discount, 10000);
        QCOMPARE(till.screen.cart().discountApprovedBy, std::optional(till.shop.owner().id));
        QCOMPARE(till.total(), u"Rp12.000"_s);
    }

    // Izin Pemilik berlaku untuk belanja sebesar waktu diizinkan, bukan untuk keranjang yang lalu dikurangi.
    void izinDiskon_gugurKalauKeranjangMengecil()
    {
        Till till;
        for (const char *key : {"minyak", "minyak", "kerupuk"})
            till.tile(key);
        const auto approve = [&] {
            whenDialog([&](Dialog *d) {
                typeInto(find<MoneyEdit>(d, u"disc.value"_s), u"20000"_s);
                typeInto(find<QLineEdit>(d, u"disc.pin"_s), u"1234"_s);
                clickOn(find<Button>(d, u"dialog.action"_s));
            });
            clickOn(till.button("cart.discount"));
        };
        approve();
        till.tile("kerupuk"); // belanjanya bertambah: izinnya tetap
        QCOMPARE(till.screen.cart().discount, 20000);
        clickOn(till.button("cart.minus.1"));
        QCOMPARE(till.screen.cart().discount, 20000); // kembali sebesar yang diizinkan
        clickOn(till.button("cart.minus.0"));
        QCOMPARE(till.screen.cart().discount, 0);
        QVERIFY(!till.screen.cart().discountApprovedBy);
        QCOMPARE(toastText(&till.screen), u"Diskonnya dihapus karena belanjanya berkurang. Minta izin Pemilik lagi."_s);
        QCOMPARE(till.total(), u"Rp23.000"_s);
        // Pemilik yang mengurangi sendiri tidak perlu mengizinkan dirinya lagi.
        clickOn(till.button("cart.plus.0"));
        approve();
        till.shop.context->user = till.shop.owner();
        clickOn(till.button("cart.minus.0"));
        QCOMPARE(till.screen.cart().discount, 20000);
    }

    void diskon_lebihBesarDariBelanja()
    {
        Till till;
        till.shop.context->user = till.shop.owner();
        till.tile("kerupuk");
        whenDialog([&](Dialog *d) {
            typeInto(find<MoneyEdit>(d, u"disc.value"_s), u"1001"_s);
            QVERIFY(!d->findChild<QLineEdit *>(u"disc.pin"_s));
            clickOn(find<Button>(d, u"dialog.action"_s));
            QCOMPARE(d->error(), u"Diskon tidak bisa lebih besar dari total belanja."_s);
            clickOn(d->back());
        });
        clickOn(till.button("cart.discount"));
        QCOMPARE(till.screen.cart().discount, 0);
    }

    void diskon_ikutTurunSaatBarangDikurangi()
    {
        Till till;
        till.tile("minyak");
        till.tile("kerupuk");
        auto cart = till.screen.cart();
        cart.discount = 5000;
        till.screen.setCart(cart);
        clickOn(till.button("cart.minus.0")); // tinggal kerupuk 1.000
        QCOMPARE(till.screen.cart().discount, 0); // diskon lama tidak masuk akal lagi
        QCOMPARE(till.total(), u"Rp1.000"_s);
    }

    void tahanDanBuka()
    {
        Till till;
        till.tile("mi");
        till.tile("minyak");
        whenDialog([&](Dialog *d) {
            typeInto(find<QLineEdit>(d, u"hold.label"_s), u"Bu Ani"_s);
            QTest::keyClick(find<QLineEdit>(d, u"hold.label"_s), Qt::Key_Return);
        });
        clickOn(till.button("cart.hold"));
        QVERIFY(till.screen.cart().lines.isEmpty());
        QCOMPARE(till.button("cart.held")->label(), u"Ditahan 1"_s);

        // Selagi ditahan, minyaknya habis terjual.
        auto &context = *till.shop.context;
        Cart other = Cart::fresh();
        other.lines << CartLine{till.shop.id("minyak"), till.shop.item("minyak").base().id, 18000};
        const auto total = context.sales().price(other).total;
        QVERIFY(context.sales().finalize(other, {PayMethod::Cash, total}, {total}, context.actor()).ok());

        whenDialog([&](Dialog *d) {
            QVERIFY(visibleTexts(d).contains(u"Bu Ani"_s));
            clickOn(find<Button>(d, u"held.open.0"_s));
        });
        clickOn(till.button("cart.held"));
        QCOMPARE(till.screen.cart().lines.size(), 2);
        QCOMPARE(till.button("cart.held")->label(), u"Ditahan 0"_s);
        QVERIFY(visibleTexts(&till.screen).contains(u"Stok tinggal 0 pcs"_s)); // baris bermasalah ditandai
    }

    // Ketikan pencariannya milik pembeli sebelumnya. Enter yang tertekan dua kali tidak menambah barang ke belanja yang dibuka.
    void bukaYangDitahan_pencarianDikosongkan()
    {
        Till till;
        Cart ani = Cart::fresh();
        ani.lines << CartLine{till.shop.id("sabun"), till.shop.item("sabun").base().id, 1000};
        QVERIFY(till.shop.context->drafts().hold(ani, u"Bu Ani"_s).ok());
        auto *search = find<QLineEdit>(&till.screen, u"cashier.search"_s);
        till.search(u"minyak"_s);
        whenDialog([](Dialog *d) { QTest::keyClick(find<Button>(d, u"held.open.0"_s), Qt::Key_Return); });
        clickOn(till.button("cart.held"));
        QCOMPARE(search->text(), QString());
        QTest::keyClick(search, Qt::Key_Return);
        QCOMPARE(till.screen.cart().lines.size(), 1);
        QCOMPARE(till.screen.cart().lines[0].itemId, till.shop.id("sabun"));
    }

    void ditahan_bisaDibuang()
    {
        Till till;
        till.tile("mi");
        whenDialog([&](Dialog *d) { clickOn(find<Button>(d, u"dialog.action"_s)); }); // tanpa nama
        clickOn(till.button("cart.hold"));
        whenDialog([&](Dialog *d) {
            QVERIFY(visibleTexts(d).contains(u"Tanpa nama"_s));
            whenDialog([&](Dialog *sure) { clickOn(find<Button>(sure, u"dialog.action"_s)); });
            clickOn(find<Button>(d, u"held.discard.0"_s));
            QTRY_VERIFY(visibleTexts(d).contains(u"Tidak ada transaksi yang ditahan"_s));
            clickOn(d->back());
        });
        clickOn(till.button("cart.held"));
        QCOMPARE(till.button("cart.held")->label(), u"Ditahan 0"_s);
    }

    void keranjangMuncul_setelahAplikasiDibukaLagi()
    {
        UiShop shop;
        shop.context->user = shop.cashier();
        Cart before;
        {
            CashierScreen screen(*shop.context);
            screen.show();
            screen.refresh();
            screen.addUnit(shop.id("mi"), shop.item("mi").base().id);
            screen.addUnit(shop.id("mi"), shop.item("mi").units[1].id);
            before = screen.cart();
        }
        shop.reopen();
        CashierScreen screen(*shop.context);
        screen.show();
        screen.refresh();
        QCOMPARE(screen.cart(), before);
        QCOMPARE(find<QLabel>(&screen, u"cart.total"_s)->text(), u"Rp131.500"_s);
    }

    void barisBaru_terlihatTanpaMenggulir()
    {
        Till till;
        Cart cart = Cart::fresh();
        for (const auto &item : till.shop.context->catalog().search({}, {})) {
            if (item.stockQty >= 1000 && item.id != till.shop.id("mi"))
                cart.lines << CartLine{item.id, item.base().id, 1000};
        }
        till.screen.setCart(cart);
        till.screen.addUnit(till.shop.id("mi"), till.shop.item("mi").base().id);
        QCoreApplication::processEvents();
        auto *rows = find<QScrollArea>(&till.screen, u"cart.rows"_s);
        auto *last = till.button(qPrintable(u"cart.plus.%1"_s.arg(cart.lines.size())));
        const auto top = last->mapTo(rows->viewport(), QPoint(0, 0)).y();
        QVERIFY2(top >= 0 && top + last->height() <= rows->viewport()->height(), qPrintable(QString::number(top)));
    }

    void kosong_menampilkanAjakan()
    {
        Till till;
        QVERIFY(visibleTexts(&till.screen).contains(u"Keranjang masih kosong"_s));
        QVERIFY(!till.button("cart.pay")->isEnabled());
        QVERIFY(!till.button("cart.hold")->isEnabled());
        till.tile("mi");
        QVERIFY(till.button("cart.pay")->isEnabled());
        QVERIFY(!visibleTexts(&till.screen).contains(u"Keranjang masih kosong"_s));
    }

    void kasirTidakMelihatModal()
    {
        Till till;
        till.tile("mi");
        const auto texts = visibleTexts(&till.screen).join(u'|');
        QVERIFY(!texts.contains(u"2.950"_s) && !texts.contains(u"odal"_s));
    }
};

KS_UI_TEST_MAIN(TstUiCashier)
#include "tst_ui_cashier.moc"
