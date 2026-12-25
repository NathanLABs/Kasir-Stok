#include "app/screens/itemform.h"
#include "app/screens/items.h"
#include "app/screens/rack.h"
#include "app/ui/rail.h"
#include "app/ui/table.h"
#include "till.h"

#include <QComboBox>
#include <QScrollArea>
#include <QScrollBar>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

// Pemilik di layar Barang.
struct Shelf : Till
{
    Shelf() : Till(true)
    {
        window.go(Page::Items);
        items = window.findChild<ItemsScreen *>();
        table = get<DataTable>("items.table");
        rail = window.findChild<Rail *>();
    }
    QStringList names()
    {
        QStringList list;
        for (int i = 0; table->isVisible() && i < table->rowCount(); ++i)
            list << table->textAt(i, 0);
        return list;
    }
    void pick(const char *key)
    {
        for (int i = 0; i < table->rowCount(); ++i) {
            if (table->idAt(i) != shop.id(key))
                continue;
            const auto index = table->model()->index(i, 0);
            table->scrollTo(index);
            QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualRect(index).center());
            return;
        }
        qFatal("%s tidak ada di daftar", key);
    }
    Button *button(const char *name) { return get<Button>(name); }
    QLineEdit *edit(const char *name) { return get<QLineEdit>(name); }
    QString label(const char *name) { return get<QLabel>(name)->text(); }
    void unit(const QString &name)
    {
        for (auto *chip : get<QWidget>("form.units")->findChildren<Button *>()) {
            if (chip->label() == name) {
                clickOn(chip);
                return;
            }
        }
        qFatal("Tidak ada satuan %s", qPrintable(name));
    }
    QStringList units()
    {
        QStringList list;
        for (const auto *chip : get<QWidget>("form.units")->findChildren<Button *>())
            list << chip->label();
        return list;
    }
    void category(const QString &name) { get<QComboBox>("form.category")->setCurrentText(name); }
    void save() { clickOn(button("form.save")); }
    bool says(const QString &text) { return visibleTexts(&window).join(u'\n').contains(text); }

    ItemsScreen *items;
    DataTable *table;
    Rail *rail;
};

} // namespace

class TstUiItems : public QObject
{
    Q_OBJECT
private slots:
    void daftar_kolomDanSaringan()
    {
        Shelf shelf;
        QVERIFY(shelf.says(u"24 barang aktif"_s));
        QCOMPARE(shelf.table->rowCount(), 24);
        QCOMPARE(shelf.names().first(), u"Air mineral 600 ml"_s);
        QCOMPARE(shelf.table->textAt(0, 1), u"Minuman"_s);
        QCOMPARE(shelf.table->textAt(0, 2), u"Sisa 4 botol"_s);
        QCOMPARE(shelf.table->textAt(0, 3), u"2.400"_s);
        QCOMPARE(shelf.table->textAt(0, 4), u"3.500"_s);
        QCOMPARE(shelf.table->textAt(0, 5), u"1.100"_s);
        clickOn(shelf.button("items.filter.1"));
        QCOMPARE(shelf.names(), (QStringList{u"Air mineral 600 ml"_s, u"Es batu"_s, u"Wafer cokelat"_s}));
        clickOn(shelf.button("items.filter.2"));
        QCOMPARE(shelf.names(), QStringList{u"Es batu"_s});
        QCOMPARE(shelf.table->textAt(0, 2), u"Habis"_s);
        clickOn(shelf.button("items.filter.3"));
        QVERIFY(shelf.says(u"Belum ada barang yang diarsipkan"_s));
        clickOn(shelf.button("items.filter.0"));
        typeInto(shelf.edit("items.search"), u"telur"_s);
        QCOMPARE(shelf.names(), QStringList{u"Telur ayam"_s});
        typeInto(shelf.edit("items.search"), shelf.barcode("sabun"));
        QCOMPARE(shelf.names(), QStringList{u"Sabun mandi"_s});
        typeInto(shelf.edit("items.search"), u"kecap"_s);
        QVERIFY(shelf.says(u"Tidak ada barang yang cocok"_s));
    }

    void tambahBarang_sampaiTampilDiRak()
    {
        Shelf shelf;
        clickOn(shelf.button("items.new"));
        QVERIFY(shelf.says(u"Barang baru"_s));
        QVERIFY(shelf.edit("form.name")->hasFocus());
        typeInto(shelf.edit("form.name"), u"  Kecap   manis "_s);
        shelf.category(u"Sembako"_s);
        shelf.unit(u"botol"_s);
        typeInto(shelf.edit("form.price"), u"9500"_s);
        typeInto(shelf.edit("form.barcode"), u"8991234500017"_s);
        typeInto(shelf.edit("form.low"), u"6"_s);
        shelf.save();
        QCOMPARE(toastText(&shelf.window), u"Barang disimpan. Isi stok awalnya lewat menu Stok."_s);
        QCOMPARE(shelf.table->rowCount(), 25);
        QVERIFY(shelf.says(u"Ubah barang"_s));
        const auto id = *shelf.table->selected(); // langsung terpilih di daftar
        const auto item = *shelf.shop.context->catalog().item(id);
        QCOMPARE(item.name, u"Kecap manis"_s);
        QCOMPARE(item.base().name, u"botol"_s);
        QCOMPARE(item.base().price, 9500);
        QCOMPARE(item.base().barcode, u"8991234500017"_s);
        QCOMPARE(item.lowQty, 6000);

        shelf.window.go(Page::Cashier);
        typeInto(shelf.search, u"kecap"_s);
        QCOMPARE(shelf.get<RackView>("cashier.rack")->items().first().name, u"Kecap manis"_s);
    }

    void caraJual_mengubahSatuan()
    {
        Shelf shelf;
        clickOn(shelf.button("items.new"));
        auto *kind = shelf.get<Segmented>("form.kind");
        QCOMPARE(shelf.units(), (QStringList{u"pcs"_s, u"bungkus"_s, u"botol"_s, u"renceng"_s, u"tabung"_s, u"galon"_s, u"batang"_s, u"Lainnya"_s}));
        clickOn(kind->button(1));
        QCOMPARE(shelf.units(), (QStringList{u"kg"_s, u"ons"_s, u"gram"_s}));
        QVERIFY(shelf.says(u"Tambah kemasan, misalnya karung"_s));
        QVERIFY(shelf.says(u"Ingatkan kalau sisa (kg)"_s));
        clickOn(kind->button(2));
        QCOMPARE(shelf.units(), (QStringList{u"liter"_s, u"ml"_s}));
        clickOn(kind->button(0));
        auto *other = shelf.edit("form.unitName");
        QVERIFY(!other->isVisible());
        shelf.unit(u"Lainnya"_s);
        QVERIFY(other->isVisible());
        QVERIFY(other->hasFocus());
        typeInto(other, u"ikat"_s);
        QVERIFY(shelf.says(u"Barcode (ikat)"_s));
        typeInto(shelf.edit("form.name"), u"Kangkung"_s);
        typeInto(shelf.edit("form.price"), u"3000"_s);
        shelf.save();
        QCOMPARE(shelf.shop.context->catalog().item(*shelf.table->selected())->base().name, u"ikat"_s);
    }

    void kemasan_untungDihitung()
    {
        Shelf shelf;
        shelf.pick("mi");
        QCOMPARE(shelf.edit("form.name")->text(), u"Mi goreng instan"_s);
        QCOMPARE(shelf.edit("form.price")->text(), u"3.500"_s);
        QCOMPARE(shelf.label("form.profit.0"), u"550"_s);
        QCOMPARE(shelf.button("form.pack.1")->label(), u"dus"_s);
        QVERIFY(shelf.says(u"40 pcs"_s));
        QCOMPARE(shelf.edit("form.packPrice.1")->text(), u"128.000"_s);
        QCOMPARE(shelf.label("form.profit.1"), u"10.000"_s);
        QVERIFY(shelf.says(u"Stok 96 pcs, modal rata-rata 2.950 per pcs. Keduanya berubah otomatis saat barang masuk."_s));
        typeInto(shelf.edit("form.price"), u"4000"_s);
        QCOMPARE(shelf.label("form.profit.0"), u"1.050"_s);
        typeInto(shelf.edit("form.packPrice.1"), u"100000"_s);
        QCOMPARE(shelf.label("form.profit.1"), u"\u221218.000"_s);
    }

    void kemasan_tambahUbahHapus()
    {
        Shelf shelf;
        shelf.pick("sabun");
        whenDialog([](Dialog *dialog) {
            QVERIFY(visibleTexts(dialog).contains(u"Isi (pcs)"_s));
            clickOn(find<Button>(dialog, u"pack.name.2"_s)); // lusin
            QCOMPARE(find<QtyEdit>(dialog, u"pack.size"_s)->text(), u"12"_s);
            clickOn(find<Button>(dialog, u"dialog.action"_s));
            QCOMPARE(dialog->error(), u"Harga jual belum diisi."_s);
            typeInto(find<MoneyEdit>(dialog, u"pack.price"_s), u"50000"_s);
            typeInto(find<QLineEdit>(dialog, u"pack.barcode"_s), u"18990000019100"_s);
            clickOn(find<Button>(dialog, u"dialog.action"_s));
        });
        clickOn(shelf.button("form.addPack"));
        QVERIFY(shelf.says(u"12 pcs"_s));
        shelf.save();
        auto item = shelf.shop.item("sabun");
        QCOMPARE(item.units.size(), 2);
        QCOMPARE(item.units[1].name, u"lusin"_s);
        QCOMPARE(item.units[1].factor, 12000);
        QCOMPARE(item.units[1].price, 50000);
        QCOMPARE(item.units[1].barcode, u"18990000019100"_s);

        whenDialog([](Dialog *dialog) {
            typeInto(find<QtyEdit>(dialog, u"pack.size"_s), u"1"_s);
            clickOn(find<Button>(dialog, u"dialog.action"_s));
            QCOMPARE(dialog->error(), u"Banyaknya belum benar."_s); // isi satu berarti sama dengan satuan dasarnya
            typeInto(find<QtyEdit>(dialog, u"pack.size"_s), u"10"_s);
            clickOn(find<Button>(dialog, u"dialog.action"_s));
        });
        clickOn(shelf.button("form.pack.1"));
        QVERIFY(shelf.says(u"10 pcs"_s));
        whenDialog([](Dialog *dialog) { clickOn(find<Button>(dialog, u"pack.remove"_s)); });
        clickOn(shelf.button("form.pack.1"));
        shelf.save();
        QCOMPARE(shelf.shop.item("sabun").units.size(), 1);
    }

    void hargaDiBawahModal_peringatan()
    {
        Shelf shelf;
        shelf.pick("mi");
        typeInto(shelf.edit("form.price"), u"2000"_s);
        whenDialog([](Dialog *dialog) {
            const auto texts = visibleTexts(dialog).join(u'\n');
            QVERIFY(texts.contains(u"Harga jual di bawah modal"_s));
            QVERIFY(texts.contains(u"Modal rata-rata 2.950 per pcs, tapi dijual 2.000. Tetap simpan?"_s));
            dialog->reject();
        });
        shelf.save();
        QCOMPARE(shelf.shop.item("mi").base().price, 3500);
        QCOMPARE(shelf.edit("form.price")->text(), u"2.000"_s); // isiannya tidak hilang
        whenDialog([](Dialog *dialog) { clickOn(find<Button>(dialog, u"dialog.action"_s)); });
        shelf.save();
        QCOMPARE(shelf.shop.item("mi").base().price, 2000);
        QCOMPARE(toastText(&shelf.window), u"Barang disimpan. Harga di transaksi lama tidak ikut berubah."_s);
    }

    void kesalahan_disebutDiIsiannya()
    {
        Shelf shelf;
        clickOn(shelf.button("items.new"));
        shelf.save();
        QVERIFY(shelf.edit("form.name")->hasFocus());
        QVERIFY(shelf.says(u"Nama belum diisi."_s));
        typeInto(shelf.edit("form.name"), u"telur ayam"_s);
        QVERIFY(!shelf.says(u"Nama belum diisi."_s)); // hilang begitu diperbaiki
        shelf.save();
        QVERIFY(shelf.edit("form.price")->hasFocus());
        QVERIFY(shelf.says(u"Harga jual belum diisi."_s));
        typeInto(shelf.edit("form.price"), u"1000"_s);
        shelf.save();
        QVERIFY(shelf.edit("form.name")->hasFocus());
        QVERIFY(shelf.says(u"Nama telur ayam sudah dipakai."_s));
        typeInto(shelf.edit("form.name"), u"Telur puyuh"_s);
        typeInto(shelf.edit("form.barcode"), shelf.barcode("sabun"));
        shelf.save();
        QVERIFY(shelf.edit("form.barcode")->hasFocus());
        QVERIFY(shelf.says(u"Barcode ini sudah dipakai Sabun mandi."_s));
        QCOMPARE(shelf.shop.context->catalog().list(ItemFilter::All, {}).size(), 24);
    }

    void caraJualTerkunci_menjelaskan()
    {
        Shelf shelf;
        shelf.pick("telur");
        auto *kind = shelf.get<Segmented>("form.kind");
        QCOMPARE(kind->current(), 1);
        QVERIFY(!kind->button(0)->isEnabled());
        QVERIFY(shelf.says(u"Cara jual tidak bisa diganti karena barang ini sudah punya riwayat stok."_s));
        for (const auto *chip : shelf.get<QWidget>("form.units")->findChildren<Button *>())
            QVERIFY(!chip->isEnabled()); // 12,5 kg tidak boleh mendadak menjadi 12,5 gram
        clickOn(shelf.button("items.new"));
        QVERIFY(kind->button(0)->isEnabled());
        QVERIFY(!shelf.says(u"Cara jual tidak bisa diganti"_s));
    }

    void arsipkanDanAktifkanLagi()
    {
        Shelf shelf;
        shelf.pick("wafer");
        clickOn(shelf.button("form.archive"));
        QCOMPARE(toastText(&shelf.window), u"Wafer cokelat diarsipkan. Riwayat penjualannya tetap ada."_s);
        QCOMPARE(shelf.table->rowCount(), 23);
        QVERIFY(shelf.shop.item("wafer").archived);
        clickOn(shelf.button("items.filter.3"));
        QCOMPARE(shelf.names(), QStringList{u"Wafer cokelat"_s});
        shelf.pick("wafer");
        QCOMPARE(shelf.button("form.archive")->label(), u"Aktifkan lagi"_s);
        QVERIFY(!shelf.button("form.save")->isVisible());
        clickOn(shelf.button("form.archive"));
        QVERIFY(!shelf.shop.item("wafer").archived);
        QCOMPARE(toastText(&shelf.window), u"Wafer cokelat aktif lagi dan tampil di rak."_s);
    }

    void perubahanBelumDisimpan_ditanya()
    {
        Shelf shelf;
        shelf.pick("mi");
        typeInto(shelf.edit("form.price"), u"3600"_s);
        // Kembali: tetap di barang yang sama
        whenDialog([](Dialog *dialog) {
            QVERIFY(visibleTexts(dialog).contains(u"Perubahan belum disimpan"_s));
            clickOn(dialog->back());
        });
        shelf.pick("minyak");
        QCOMPARE(shelf.table->selected(), shelf.shop.id("mi"));
        QCOMPARE(shelf.edit("form.price")->text(), u"3.600"_s);
        // Simpan
        whenDialog([](Dialog *dialog) { clickOn(find<Button>(dialog, u"dialog.action"_s)); });
        shelf.pick("minyak");
        QCOMPARE(shelf.shop.item("mi").base().price, 3600);
        QCOMPARE(shelf.edit("form.name")->text(), u"Minyak goreng 1 L"_s);
        // Buang, saat pindah menu
        typeInto(shelf.edit("form.price"), u"99000"_s);
        whenDialog([](Dialog *dialog) { clickOn(dialog->back()); });
        shelf.window.go(Page::Cashier);
        QCOMPARE(shelf.window.current(), Page::Items);
        whenDialog([](Dialog *dialog) { clickOn(find<Button>(dialog, u"unsaved.discard"_s)); });
        shelf.window.go(Page::Cashier);
        QCOMPARE(shelf.window.current(), Page::Cashier);
        QCOMPARE(shelf.shop.item("minyak").base().price, 22000);
        // Tanpa perubahan: tidak ditanya
        shelf.window.go(Page::Items);
        shelf.pick("mi");
        shelf.pick("minyak");
        QCOMPARE(shelf.edit("form.name")->text(), u"Minyak goreng 1 L"_s);
    }

    // Nama satuannya disimpan dalam bahasa waktu barangnya dibuat.
    void satuanBahasaLain_tidakBerubah()
    {
        LanguageManager language;
        for (const bool withStock : {false, true}) {
            language.set(u"id"_s);
            Shelf shelf;
            auto &context = *shelf.shop.context;
            const auto saved = context.catalog().saveItem({{}, u"Bawang merah"_s, shelf.shop.item("telur").categoryId, SellKind::Weight, 0,
                                                           {ItemUnit{0, u"ons"_s, 1000, true, 4000, {}}}}, context.actor());
            QVERIFY(saved.ok());
            if (withStock)
                QVERIFY(context.stock().receive(saved.value(), context.catalog().item(saved.value())->base().id, 5000, 15000, context.actor()).ok());
            language.set(u"en"_s);
            shelf.window.go(Page::Cashier);
            shelf.window.go(Page::Items);
            shelf.shop.ids.insert(u"bawang"_s, saved.value());
            shelf.pick("bawang");
            QVERIFY(shelf.units().contains(u"ons"_s));
            typeInto(shelf.edit("form.price"), u"4500"_s);
            shelf.save();
            QCOMPARE(shelf.shop.item("bawang").base().price, 4500);
            QCOMPARE(shelf.shop.item("bawang").base().name, u"ons"_s);
        }
    }

    void ingatkanNol_berartiTidakDiingatkan()
    {
        Shelf shelf;
        shelf.pick("mi");
        typeInto(shelf.edit("form.low"), u"0"_s); // sama dengan contoh isiannya
        shelf.save();
        QCOMPARE(shelf.shop.item("mi").lowQty, 0);
    }

    void kembali_menutupBarangYangDibuka()
    {
        Shelf shelf;
        shelf.pick("mi");
        clickOn(shelf.button("form.back"));
        QVERIFY(!shelf.edit("form.name")->isVisible());
        QVERIFY(!shelf.table->selected());
        shelf.pick("mi"); // bisa dibuka lagi
        QVERIFY(shelf.edit("form.name")->isVisible());
    }

    // Mengklik cara jual yang sudah aktif bukan perubahan.
    void caraJualDiklikLagi_kemasanTetap()
    {
        Shelf shelf;
        shelf.pick("mi");
        clickOn(shelf.get<Segmented>("form.kind")->button(0));
        QVERIFY(!shelf.window.findChild<ItemForm *>()->isDirty());
        typeInto(shelf.edit("form.price"), u"3600"_s);
        shelf.save();
        const auto item = shelf.shop.item("mi");
        QCOMPARE(item.base().price, 3600);
        QCOMPARE(item.units.size(), 2);
        QCOMPARE(item.units[1].price, 128'000);
    }

    // Salah pilih Timbangan lalu kembali ke Hitungan: kemasan yang sudah diisi tidak hilang.
    void caraJualBolakBalik_kemasanTetap()
    {
        Shelf shelf;
        auto &context = *shelf.shop.context;
        const auto saved = context.catalog().saveItem({{}, u"Kacang"_s, shelf.shop.item("mi").categoryId, SellKind::Count, 0,
                                                       {ItemUnit{0, u"bungkus"_s, 1000, true, 2000, {}},
                                                        ItemUnit{0, u"dus"_s, 20'000, false, 38'000, u"777001"_s}}}, context.actor());
        QVERIFY(saved.ok());
        shelf.shop.ids.insert(u"kacang"_s, saved.value());
        shelf.window.go(Page::Cashier);
        shelf.window.go(Page::Items);
        shelf.pick("kacang");
        auto *kind = shelf.get<Segmented>("form.kind");
        clickOn(kind->button(1));
        QVERIFY(!shelf.window.findChild<Button *>(u"form.pack.1"_s)); // isi dus dalam bungkus tidak berlaku untuk kiloan
        clickOn(kind->button(0));
        QVERIFY(shelf.window.findChild<Button *>(u"form.pack.1"_s));
        QVERIFY(!shelf.window.findChild<ItemForm *>()->isDirty());
        shelf.pick("mi"); // kemasan barang lain tidak terbawa
        clickOn(shelf.button("items.new"));
        clickOn(kind->button(1));
        clickOn(kind->button(0));
        QVERIFY(!shelf.window.findChild<Button *>(u"form.pack.1"_s));
    }

    void arsipkan_menanyakanPerubahan()
    {
        Shelf shelf;
        shelf.pick("mi");
        typeInto(shelf.edit("form.price"), u"4000"_s);
        whenDialog([](Dialog *dialog) { clickOn(dialog->back()); });
        clickOn(shelf.button("form.archive"));
        QVERIFY(!shelf.shop.item("mi").archived);
        QCOMPARE(shelf.edit("form.price")->text(), u"4.000"_s);
        whenDialog([](Dialog *dialog) { clickOn(find<Button>(dialog, u"dialog.action"_s)); }); // Simpan
        clickOn(shelf.button("form.archive"));
        QVERIFY(shelf.shop.item("mi").archived);
        QCOMPARE(shelf.shop.item("mi").base().price, 4000);
        shelf.pick("minyak");
        typeInto(shelf.edit("form.price"), u"99000"_s);
        whenDialog([](Dialog *dialog) { clickOn(find<Button>(dialog, u"unsaved.discard"_s)); });
        clickOn(shelf.button("form.archive"));
        QVERIFY(shelf.shop.item("minyak").archived);
        QCOMPARE(shelf.shop.item("minyak").base().price, 22'000);
    }

    void kembali_menutupFormulirBaru()
    {
        Shelf shelf;
        shelf.pick("mi");
        clickOn(shelf.button("items.new"));
        clickOn(shelf.button("form.back"));
        QCOMPARE(shelf.edit("form.name")->text(), u"Mi goreng instan"_s); // kembali ke barang sebelumnya
        QCOMPARE(shelf.table->selected(), shelf.shop.id("mi"));
    }

    void angkaMenipis_diMenu()
    {
        Shelf shelf;
        QCOMPARE(shelf.rail->badge(Page::Items), 3);
        shelf.pick("air");
        typeInto(shelf.edit("form.low"), u"2"_s);
        shelf.save();
        QCOMPARE(shelf.rail->badge(Page::Items), 2);
        shelf.window.go(Page::Cashier);
        shelf.screen->setCart([&] {
            Cart cart = Cart::fresh();
            cart.lines << CartLine{shelf.shop.id("minyak"), shelf.shop.item("minyak").base().id, 7000}; // 18 menjadi 11, pengingatnya 12
            return cart;
        }());
        shelf.shortcut(Qt::Key_F12);
        shelf.shortcut(Qt::Key_Return);
        QCOMPARE(shelf.sales(), 1);
        QCOMPARE(shelf.rail->badge(Page::Items), 3); // langsung ikut setelah terjual
    }

    void kategori_tambahUbahHapus()
    {
        Shelf shelf;
        whenDialog([](Dialog *dialog) {
            clickOn(find<Button>(dialog, u"category.remove.0"_s));
            QCOMPARE(dialog->error(), u"Kategori ini masih dipakai 7 barang."_s);
            typeInto(find<QLineEdit>(dialog, u"category.name.3"_s), u"Sabun dan sampo"_s);
            clickOn(find<Button>(dialog, u"category.add"_s));
            auto *name = find<QLineEdit>(dialog, u"category.name.5"_s);
            QCOMPARE(dialog->focusWidget(), name);
            clickOn(find<Button>(dialog, u"dialog.action"_s));
            QCOMPARE(dialog->error(), u"Nama belum diisi."_s);
            typeInto(name, u"minuman"_s);
            clickOn(find<Button>(dialog, u"dialog.action"_s));
            QCOMPARE(dialog->error(), u"Nama minuman sudah dipakai."_s);
            typeInto(name, u"Rokok"_s);
            clickOn(find<Button>(dialog, u"dialog.action"_s));
        });
        clickOn(shelf.button("items.categories"));
        QStringList names;
        for (const auto &c : shelf.shop.context->catalog().categories())
            names << c.name;
        QCOMPARE(names, (QStringList{u"Sembako"_s, u"Minuman"_s, u"Jajanan"_s, u"Sabun dan sampo"_s, u"Lainnya"_s, u"Rokok"_s}));
        QVERIFY(shelf.get<QComboBox>("form.category")->findText(u"Rokok"_s) >= 0);

        whenDialog([](Dialog *dialog) {
            clickOn(find<Button>(dialog, u"category.remove.5"_s)); // belum dipakai
            QVERIFY(dialog->error().isEmpty());
            clickOn(dialog->back());
        });
        clickOn(shelf.button("items.categories"));
        QCOMPARE(shelf.shop.context->catalog().categories().size(), 5);
    }

    void scanDiFormulir_mengisiBarcode()
    {
        Shelf shelf;
        clickOn(shelf.button("items.new"));
        typeInto(shelf.edit("form.name"), u"Kecap manis"_s);
        shelf.edit("form.barcode")->setFocus();
        shelf.scan(u"8991234500017"_s);
        QCOMPARE(shelf.edit("form.barcode")->text(), u"8991234500017"_s);
        QCOMPARE(shelf.shop.context->catalog().list(ItemFilter::All, {}).size(), 24); // Enter dari scanner tidak menyimpan
        QVERIFY(shelf.says(u"Barang baru"_s));

        shelf.edit("form.barcode")->clear();
        shelf.edit("form.name")->setFocus(); // kursor di tempat lain: tetap masuk ke barcode
        shelf.scan(u"8991234500024"_s);
        QCOMPARE(shelf.edit("form.name")->text(), u"Kecap manis"_s);
        QCOMPARE(shelf.edit("form.barcode")->text(), u"8991234500024"_s);
        shelf.scan(u"8991234500024"_s); // barang yang sama di-scan lagi
        QVERIFY(!QApplication::activeModalWidget());

        whenDialog([&](Dialog *dialog) {
            shelf.target = dialog->windowHandle();
            shelf.scan(u"18991234500021"_s);
            shelf.target = nullptr;
            QCOMPARE(find<QLineEdit>(dialog, u"pack.barcode"_s)->text(), u"18991234500021"_s);
            dialog->reject();
        });
        clickOn(shelf.button("form.addPack"));
    }

    // Barang berikutnya sudah di-scan, padahal yang ini belum disimpan. Barcode-nya tidak boleh tertukar.
    void scanBarangBerikutnya_menanyakanYangBelumDisimpan()
    {
        const auto kecap = u"8991234500017"_s, sirup = u"8997654300028"_s;
        Shelf shelf;
        shelf.scan(kecap);
        shelf.scan(sirup); // belum ada yang diketik: salah scan, langsung diganti
        QCOMPARE(shelf.edit("form.barcode")->text(), sirup);
        shelf.scan(kecap);
        shelf.human(u"Kecap manis"_s);
        shelf.press(Qt::Key_Return, u"\r"_s, 200);
        shelf.human(u"9500"_s);
        shelf.press(Qt::Key_Return, u"\r"_s, 200);
        QVERIFY(!shelf.edit("form.barcode")->hasFocus()); // sudah terisi, jadi dilewati
        QString question;
        whenDialog([&](Dialog *d) {
            question = visibleTexts(d).join(u' ');
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        shelf.scan(sirup);
        QVERIFY2(question.contains(u"Kecap manis"_s), qPrintable(question));
        const auto &catalog = shelf.shop.context->catalog();
        QVERIFY(catalog.findBarcode(kecap));
        QCOMPARE(catalog.item(catalog.findBarcode(kecap)->itemId)->name, u"Kecap manis"_s);
        QVERIFY(!catalog.findBarcode(sirup));
        QCOMPARE(shelf.edit("form.barcode")->text(), sirup); // formulir baru untuk yang baru di-scan
        QCOMPARE(shelf.edit("form.name")->text(), QString());
    }

    // Roda mouse di atas pilihan menggulir formulirnya, bukan mengganti kategorinya.
    void rodaMouse_tidakMenggantiKategori()
    {
        Shelf shelf;
        shelf.pick("mi");
        auto *category = shelf.get<QComboBox>("form.category");
        const auto before = category->currentText();
        for (const bool focused : {false, true}) {
            if (focused)
                category->setFocus();
            const auto global = middleOf(category);
            for (const int turn : {-120, 120, -120}) {
                QWheelEvent event(shelf.window.mapFromGlobal(global), global, {}, QPoint(0, turn), Qt::NoButton, Qt::NoModifier, Qt::NoScrollPhase, false);
                QCoreApplication::sendEvent(shelf.window.windowHandle(), &event);
            }
            QCOMPARE(category->currentText(), before);
        }
    }

    void kategori_klikDuaKaliHapus_hanyaSatu()
    {
        const HumanClicks clicks;
        UiShop shop(UiShop::Fill::People); // belum ada barang, jadi semua kategori boleh dihapus
        MainWindow window(*shop.context);
        window.enter(shop.owner());
        window.resize(1366, 688);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        window.go(Page::Items);
        const auto count = [&] { return int(shop.context->catalog().categories().size()); };
        const int all = count();
        whenDialog([&](Dialog *d) {
            const auto where = middleOf(find<Button>(d, u"category.remove.2"_s));
            clickAt(where);
            clickAt(where);
            QCOMPARE(count(), all - 1);
            clicks.wait();

            // Dua Enter yang datang selagi komputernya tersendat, di baris paling bawah.
            auto *last = find<Button>(d, u"category.remove.%1"_s.arg(count() - 1));
            last->setFocus(Qt::TabFocusReason);
            for (int i = 0; i < 2; ++i)
                QCoreApplication::postEvent(d->windowHandle(), new QKeyEvent(QEvent::KeyPress, Qt::Key_Return, Qt::NoModifier, u"\r"_s));
            QCoreApplication::processEvents();
            QCOMPARE(count(), all - 2);
            QTest::keyClick(last, Qt::Key_Return); // tombol yang sudah diganti tidak berbuat apa-apa lagi
            QCOMPARE(count(), all - 2);
            if (d->isVisible())
                d->reject();
        });
        clickOn(find<Button>(&window, u"items.categories"_s));
    }

    // Kursornya ada di kolom barcode waktu di-scan. Barang berikutnya yang di-scan tidak menggantikan barcode itu.
    void scanDuaBarangBeruntun_barcodePertamaTetap()
    {
        const auto kecap = u"8991234500017"_s, sirup = u"8997654300028"_s;
        Shelf shelf;
        clickOn(shelf.button("items.new"));
        shelf.human(u"Kecap manis"_s);
        shelf.press(Qt::Key_Return, u"\r"_s, 300);
        shelf.human(u"9500"_s);
        shelf.press(Qt::Key_Return, u"\r"_s, 300);
        QVERIFY(shelf.edit("form.barcode")->hasFocus());
        shelf.scan(shelf.barcode("sabun")); // milik barang lain: scan berikutnya menggantikannya
        QVERIFY(shelf.edit("form.barcode")->hasFocus());
        shelf.scan(kecap);
        QCOMPARE(shelf.edit("form.barcode")->text(), kecap);
        bool asked = false;
        whenDialog([&](Dialog *d) {
            asked = true;
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        shelf.scan(sirup);
        QVERIFY(asked);
        const auto &catalog = shelf.shop.context->catalog();
        QVERIFY(catalog.findBarcode(kecap));
        QCOMPARE(catalog.item(catalog.findBarcode(kecap)->itemId)->name, u"Kecap manis"_s);
        QCOMPARE(shelf.edit("form.barcode")->text(), sirup);
    }

    // Ketikan setelah menyimpan mencari barang lain, bukan menyambung pencarian yang lama.
    void selesaiDiFormulir_pencarianLamaTerganti()
    {
        for (const char *button : {"form.save", "form.back"}) {
            Shelf shelf;
            typeInto(shelf.edit("items.search"), u"kopi"_s);
            shelf.pick("kopi");
            clickAt(middleOf(shelf.button(button)));
            shelf.human(u"gula"_s);
            QCOMPARE(shelf.edit("items.search")->text(), u"gula"_s);
        }
    }

    // Laptop kecil: formulirnya bisa tergulir ke bagian lain waktu disimpan. Isian yang salah dan pesannya harus terlihat.
    void ditolak_isianDanPesannyaTerlihat()
    {
        Shelf shelf;
        shelf.window.resize(1280, 640);
        shelf.pick("kopi"); // punya kemasan, jadi formulirnya panjang
        auto *bar = shelf.window.findChild<ItemForm *>()->findChild<QScrollArea *>()->verticalScrollBar();
        QCoreApplication::processEvents();
        QVERIFY(bar->maximum() > 0);
        const auto refused = [&](const char *name, const QString &message) {
            clickOn(shelf.button("form.save"));
            const auto *said = labelSaying(&shelf.window, message);
            return shelf.edit(name)->hasFocus() && seenWhole(shelf.edit(name)) && said && said->isVisible() && seenWhole(said);
        };
        const auto barcode = shelf.edit("form.barcode")->text();
        typeInto(shelf.edit("form.barcode"), shelf.barcode("sabun"));
        bar->setValue(0);
        QVERIFY(refused("form.barcode", u"Barcode ini sudah dipakai Sabun mandi."_s));
        typeInto(shelf.edit("form.barcode"), barcode);
        typeInto(shelf.edit("form.name"), u"Sabun mandi"_s);
        bar->setValue(bar->maximum());
        QVERIFY(refused("form.name", u"Nama Sabun mandi sudah dipakai."_s));
        typeInto(shelf.edit("form.name"), u"Kopi hitam sachet"_s);
        typeInto(shelf.edit("form.price"), u"0"_s);
        bar->setValue(bar->maximum());
        clickOn(shelf.button("form.save"));
        QVERIFY(shelf.edit("form.price")->hasFocus());
        QVERIFY(seenWhole(shelf.edit("form.price")));

        // Enter juga membawa isian berikutnya ke tempat yang terlihat.
        typeInto(shelf.edit("form.price"), u"16000"_s);
        shelf.edit("form.barcode")->clear();
        shelf.edit("form.price")->setFocus();
        bar->setValue(0);
        QTest::keyClick(shelf.edit("form.price"), Qt::Key_Return);
        QVERIFY(shelf.edit("form.barcode")->hasFocus());
        QVERIFY(seenWhole(shelf.edit("form.barcode")));
    }

    // Formulir dengan banyak kemasan masih memanjang sesaat setelah harganya diketik.
    void enterKeBarcode_kemasanBanyak_terlihat()
    {
        Shelf shelf;
        shelf.window.resize(1280, 640);
        clickOn(shelf.button("items.new"));
        shelf.human(u"Kopi bubuk"_s);
        for (int i = 0; i < 3; ++i) {
            whenDialog([&](Dialog *d) {
                clickOn(find<Button>(d, u"pack.name.%1"_s.arg(i)));
                typeInto(find<QLineEdit>(d, u"pack.size"_s), QString::number(10 * (i + 1)));
                typeInto(find<QLineEdit>(d, u"pack.price"_s), QString::number(24'000 * (i + 1)));
                clickOn(find<Button>(d, u"dialog.action"_s));
            });
            clickOn(shelf.button("form.addPack"));
        }
        shelf.edit("form.name")->setFocus();
        shelf.press(Qt::Key_Return, u"\r"_s, 300);
        shelf.human(u"2500"_s);
        shelf.press(Qt::Key_Return, u"\r"_s, 300);
        QVERIFY(shelf.edit("form.barcode")->hasFocus());
        QTest::qWait(100);
        QVERIFY(seenWhole(shelf.edit("form.barcode")));
    }

    // Setelah disimpan atau ditutup, yang berikutnya adalah mencari atau scan barang lain.
    void selesaiDiFormulir_kembaliKePencarian()
    {
        Shelf shelf;
        shelf.pick("mi");
        shelf.edit("form.barcode")->setFocus();
        clickAt(middleOf(shelf.button("form.save")));
        QVERIFY(shelf.edit("items.search")->hasFocus());
        shelf.scan(shelf.barcode("minyak")); // bukan barcode baru untuk mi
        QCOMPARE(shelf.edit("form.name")->text(), shelf.shop.item("minyak").name);
        shelf.edit("form.name")->setFocus();
        clickAt(middleOf(shelf.button("form.back")));
        QVERIFY(shelf.edit("items.search")->hasFocus());
    }

    // Salah pilih cara jual lalu kembali: satuannya tidak diam-diam menjadi pcs.
    void caraJualBolakBalik_satuannyaTetap()
    {
        Shelf shelf;
        clickOn(shelf.button("items.new"));
        auto *kind = shelf.get<Segmented>("form.kind");
        const auto chosen = [&] {
            for (auto *chip : shelf.get<QWidget>("form.units")->findChildren<Button *>()) {
                if (chip->isChecked())
                    return chip->label();
            }
            return QString();
        };
        shelf.unit(u"botol"_s);
        clickOn(kind->button(1));
        QCOMPARE(chosen(), u"kg"_s);
        shelf.unit(u"ons"_s);
        clickOn(kind->button(0));
        QCOMPARE(chosen(), u"botol"_s);
        clickOn(kind->button(1));
        QCOMPARE(chosen(), u"ons"_s);
        clickOn(kind->button(0));
        shelf.unit(u"Lainnya"_s);
        typeInto(shelf.edit("form.unitName"), u"ikat"_s);
        clickOn(kind->button(1));
        clickOn(kind->button(0));
        QCOMPARE(chosen(), u"Lainnya"_s);
        QCOMPARE(shelf.edit("form.unitName")->text(), u"ikat"_s);
    }

    // Formulir berikutnya selalu mulai dari atas, supaya namanya terlihat.
    void barangBerikutnya_formulirnyaDariAtas()
    {
        Shelf shelf;
        shelf.window.resize(1280, 640);
        shelf.pick("mi");
        auto *bar = shelf.window.findChild<ItemForm *>()->findChild<QScrollArea *>()->verticalScrollBar();
        QCoreApplication::processEvents();
        QVERIFY(bar->maximum() > 0);
        bar->setValue(bar->maximum());
        shelf.pick("minyak");
        QCOMPARE(bar->value(), 0);
        bar->setValue(bar->maximum());
        clickOn(shelf.button("items.new"));
        QCOMPARE(bar->value(), 0);
    }

    // Nama kemasan yang panjang mengalah, harganya tidak.
    void kemasanNamaPanjang_hargaTetapTerlihat()
    {
        for (const auto &code : {u"id"_s, u"en"_s}) {
            LanguageManager language;
            language.set(code);
            Shelf shelf;
            auto &catalog = shelf.shop.context->catalog();
            const QList<ItemUnit> units{{0, u"kg"_s, 1000, true, 15'000, {}}, {0, u"karung 5 kg"_s, 5'000, false, 73'000, {}},
                                        {0, u"karung besar 25 kg"_s, 25'000, false, 1'360'000, {}}};
            const auto id = catalog.saveItem({{}, u"Beras premium"_s, shelf.shop.item("mi").categoryId, SellKind::Weight, 0, units}, shelf.shop.context->actor()).value();
            QVERIFY(shelf.shop.context->stock().receive(id, catalog.item(id)->base().id, 100'000, 1'250'000, shelf.shop.context->actor()).ok());
            shelf.window.go(Page::Items);
            shelf.window.findChild<ItemForm *>()->edit(id);
            for (const char *name : {"form.price", "form.packPrice.1", "form.packPrice.2"})
                QCOMPARE(seenPercent(shelf.edit(name)), 100);
            language.set(u"id"_s);
        }
    }

    void scanDiDaftar_membukaBarangnya()
    {
        Shelf shelf;
        shelf.scan(shelf.barcode("sabun"));
        QCOMPARE(shelf.edit("form.name")->text(), u"Sabun mandi"_s);
        QCOMPARE(shelf.table->selected(), shelf.shop.id("sabun"));
        shelf.scan(u"8991234500017"_s); // belum ada: langsung formulir baru
        QVERIFY(shelf.says(u"Barang baru"_s));
        QCOMPARE(shelf.edit("form.barcode")->text(), u"8991234500017"_s);
        QVERIFY(shelf.edit("form.name")->hasFocus());
    }

    void tambahDariKasir_barcodenyaTerisi()
    {
        Shelf shelf;
        shelf.window.go(Page::Cashier);
        shelf.scan(u"8991234567890"_s);
        clickOn(find<Button>(shelf.screen, u"empty.action"_s));
        QCOMPARE(shelf.window.current(), Page::Items);
        QCOMPARE(shelf.edit("form.barcode")->text(), u"8991234567890"_s);
        QVERIFY(shelf.edit("form.name")->hasFocus());
    }

    void tokoBaru_kosong()
    {
        UiShop shop(UiShop::Fill::People);
        MainWindow window(*shop.context);
        window.enter(shop.owner());
        window.resize(1366, 688);
        window.show();
        window.go(Page::Items);
        const auto texts = visibleTexts(&window);
        QVERIFY(texts.contains(u"Belum ada barang"_s));
        clickOn(find<Button>(window.findChild<ItemsScreen *>(), u"empty.action"_s));
        QVERIFY(visibleTexts(&window).contains(u"Barang baru"_s));
    }
};

KS_UI_TEST_MAIN(TstUiItems)
#include "tst_ui_items.moc"
