#include "app/dialogs/discount.h"
#include "till.h"

#include <QTimer>

using namespace ks;
using namespace Qt::StringLiterals;

class TstShortcuts : public QObject
{
    Q_OBJECT
private slots:
    void daftarnya()
    {
        Till till;
        whenDialog([](Dialog *dialog) {
            const auto texts = visibleTexts(dialog);
            for (const auto &text : {u"Pintasan"_s, u"Cari barang"_s, u"Ubah banyaknya barang terakhir"_s, u"Diskon"_s, u"Tahan transaksi"_s,
                                     u"Buka transaksi yang ditahan"_s, u"Bayar"_s, u"Pilih cara bayar"_s,
                                     u"Selesaikan pembayaran, atau mulai transaksi baru"_s, u"Hapus baris yang disorot"_s, u"Kembali"_s})
                QVERIFY2(texts.contains(text), qPrintable(text));
            dialog->reject();
        });
        till.shortcut(Qt::Key_F1);
    }

    void cari()
    {
        Till till;
        till.add("mi");
        typeInto(till.search, u"beras"_s);
        till.get<Button>("cart.pay")->setFocus();
        till.shortcut(Qt::Key_F2);
        QVERIFY(till.search->hasFocus());
        QCOMPARE(till.search->selectedText(), u"beras"_s);
    }

    void ubahBarangTerakhir()
    {
        Till till;
        till.add("mi");
        till.add("minyak");
        whenDialog([](Dialog *dialog) {
            typeInto(find<QtyEdit>(dialog, u"qty.value"_s), u"4"_s);
            QTest::keyClick(find<QtyEdit>(dialog, u"qty.value"_s), Qt::Key_Return);
        });
        till.shortcut(Qt::Key_F3);
        QCOMPARE(till.lines()[0].qty, 1000);
        QCOMPARE(till.lines()[1].qty, 4000);
    }

    void diskon()
    {
        Till till;
        till.add("minyak");
        whenDialog([](Dialog *dialog) {
            typeInto(find<MoneyEdit>(dialog, u"disc.value"_s), u"2000"_s);
            QTest::keyClick(find<MoneyEdit>(dialog, u"disc.value"_s), Qt::Key_Return);
        });
        till.shortcut(Qt::Key_F4);
        QCOMPARE(till.screen->cart().discount, 2000);
    }

    void tahanLaluBuka()
    {
        Till till;
        till.add("mi");
        whenDialog([](Dialog *dialog) { QTest::keyClick(find<QLineEdit>(dialog, u"hold.label"_s), Qt::Key_Return); });
        till.shortcut(Qt::Key_F6);
        QVERIFY(till.lines().isEmpty());
        whenDialog([](Dialog *dialog) { clickOn(find<Button>(dialog, u"held.open.0"_s)); });
        till.shortcut(Qt::Key_F7);
        QCOMPARE(till.lines().size(), 1);
    }

    void caraBayar()
    {
        Till till;
        till.add("mi");
        till.shortcut(Qt::Key_1, Qt::ControlModifier); // belum membayar: tidak ada akibatnya
        QVERIFY(!till.paying());
        till.shortcut(Qt::Key_F12);
        auto *method = till.get<Segmented>("pay.method");
        till.shortcut(Qt::Key_2, Qt::ControlModifier);
        QCOMPARE(method->current(), 1);
        till.shortcut(Qt::Key_3, Qt::ControlModifier);
        QCOMPARE(method->current(), 2);
        till.shortcut(Qt::Key_1, Qt::ControlModifier);
        QCOMPARE(method->current(), 0);
        QVERIFY(till.get<MoneyEdit>("pay.received")->hasFocus());
    }

    void hapusBaris()
    {
        Till till;
        till.add("mi");
        till.add("minyak");
        till.add("sabun");
        till.shortcut(Qt::Key_F2);
        till.human(u"x"_s);
        till.press(Qt::Key_Home, {}, 200);
        till.shortcut(Qt::Key_Delete); // masih ada tulisan: Del menghapus huruf, bukan barang
        QVERIFY(till.search->text().isEmpty());
        QCOMPARE(till.lines().size(), 3);
        till.shortcut(Qt::Key_Delete); // baris terakhir disorot
        QCOMPARE(till.lines().size(), 2);
        QCOMPARE(till.lines()[1].itemId, till.shop.id("minyak"));
        QCOMPARE(toastText(&till.window), u"Sabun mandi dihapus dari keranjang."_s); // supaya ketahuan kalau tidak sengaja
        till.shortcut(Qt::Key_Delete); // sorotannya pindah ke baris di atasnya
        QCOMPARE(till.lines().size(), 1);
    }

    // Yang lebih penting didahulukan: pembeli akan membayar lebih dari yang dijanjikan.
    void hapusBaris_diskonGugurDiberitahukan()
    {
        Till till;
        for (const char *key : {"minyak", "minyak", "kerupuk"})
            till.add(key);
        whenDialog([](Dialog *d) {
            typeInto(find<MoneyEdit>(d, u"disc.value"_s), u"20000"_s);
            typeInto(find<QLineEdit>(d, u"disc.pin"_s), u"1234"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        till.shortcut(Qt::Key_F4);
        QCOMPARE(till.screen->cart().discount, 20'000);
        till.shortcut(Qt::Key_Delete);
        QCOMPARE(till.lines().size(), 1);
        QCOMPARE(till.screen->cart().discount, 0);
        QCOMPARE(toastText(&till.window), u"Diskonnya dihapus karena belanjanya berkurang. Minta izin Pemilik lagi."_s);
    }

    void kembali()
    {
        Till till;
        till.add("mi");
        till.shortcut(Qt::Key_F12);
        QVERIFY(till.paying());
        till.shortcut(Qt::Key_Escape);
        QVERIFY(!till.paying());
        QCOMPARE(till.lines().size(), 1);
        typeInto(till.search, u"beras"_s);
        till.shortcut(Qt::Key_Escape); // dari hasil pencarian kembali ke rak
        QVERIFY(till.search->text().isEmpty());
        QCOMPARE(till.lines().size(), 1);
    }

    // Kata yang dicari untuk pembeli sebelumnya tidak ikut ke pembeli berikutnya.
    void pembeliBerikutnya_mulaiDariPencarianKosong()
    {
        Till till;
        const auto enter = [&](int gap) { till.press(Qt::Key_Return, u"\r"_s, gap); };
        const auto pickMinyak = [&] {
            till.human(u"minyak"_s);
            auto *rack = till.get<RackView>("cashier.rack");
            clickAt(rack->viewport()->mapToGlobal(rack->tileRect(till.shop.id("minyak")).center()));
            QCOMPARE(till.lines().size(), 1);
        };
        pickMinyak();
        till.shortcut(Qt::Key_F12);
        enter(300);
        QCOMPARE(till.sales(), 1);
        QTest::qWait(700);
        enter(800); // Transaksi baru
        QCOMPARE(till.search->text(), QString());
        enter(150); // tertekan sekali lagi
        QCOMPARE(till.lines().size(), 0);

        pickMinyak();
        whenDialog([&](Dialog *d) {
            till.target = d->windowHandle();
            enter(150);
            till.target = nullptr;
        });
        till.shortcut(Qt::Key_F6);
        QCOMPARE(till.search->text(), QString());
        enter(150);
        QCOMPARE(till.lines().size(), 0);
        QCOMPARE(till.shop.context->drafts().held().size(), 1);
    }

    // Hasil pencarian diklik, lalu bayar, dan pembelinya masih mau menambah. Ketikan berikutnya mencari yang baru.
    void kembaliDariBayar_ketikanMenggantikanPencarianLama()
    {
        Till till;
        till.human(u"kopi"_s);
        auto *rack = till.get<RackView>("cashier.rack");
        clickAt(rack->viewport()->mapToGlobal(rack->tileRect(till.shop.id("kopi")).center()));
        till.shortcut(Qt::Key_F12);
        till.shortcut(Qt::Key_Escape);
        till.human(u"teh"_s);
        QCOMPARE(till.search->text(), u"teh"_s);
        till.press(Qt::Key_Return, u"\r"_s, 300);
        QCOMPARE(till.lines().size(), 2);
        QCOMPARE(till.lines()[1].itemId, till.shop.id("teh"));
    }

    // Kasir sudah mengetik barang pembeli berikutnya selagi menunggu QRIS. Spasinya tidak boleh menyelesaikan pembayaran.
    void menungguQris_mengetikTidakMenyelesaikan()
    {
        for (const auto method : {Qt::Key_2, Qt::Key_3}) {
            Till till;
            till.add("minyak");
            till.shortcut(Qt::Key_F12);
            till.shortcut(method, Qt::ControlModifier);
            QVERIFY(till.get<Button>("pay.finish")->hasFocus());
            till.human(u"gula pasir"_s);
            QCOMPARE(till.sales(), 0);
            QVERIFY(till.get<Button>("pay.finish")->isVisible());
            till.press(Qt::Key_Return, u"\r"_s, 800);
            QTest::qWait(350); // Enter yang terlalu cepat setelah ketikan dianggap dari scanner
            till.press(Qt::Key_Return, u"\r"_s, 800);
            QCOMPARE(till.sales(), 1);
        }
    }

    // Kembaliannya masih tampil, dan kasir langsung mengetik barang pembeli berikutnya.
    void kembalianTampil_mengetikMemulaiTransaksiBaru()
    {
        Till till;
        till.add("sabun");
        till.shortcut(Qt::Key_F12);
        till.press(Qt::Key_Return, u"\r"_s, 300);
        QVERIFY(till.get<Button>("done.new")->hasFocus());
        till.press(Qt::Key_Space, u" "_s, 50); // tertekan tidak sengaja: kembaliannya tetap tampil
        QVERIFY(till.get<Button>("done.new")->isVisible());
        QTest::qWait(700);
        till.press(Qt::Key_Space, u" "_s, 700);
        QVERIFY(till.get<Button>("done.new")->isVisible());
        till.human(u"minyak goreng"_s);
        QCOMPARE(till.search->text(), u"minyak goreng"_s);
        till.press(Qt::Key_Return, u"\r"_s, 200);
        QCOMPARE(till.lines().size(), 1);
        QCOMPARE(till.lines()[0].itemId, till.shop.id("minyak"));
        QCOMPARE(till.sales(), 1);
    }

    // Disknya sempat penuh, jadi keranjang ini hanya ada di layar. Membuka yang ditahan tidak boleh menghilangkannya.
    void belumTersimpan_laluBukaYangDitahan()
    {
        Till till;
        till.add("sabun");
        QVERIFY(till.shop.context->drafts().hold(till.screen->cart(), u"Pembeli B"_s).ok());
        till.screen->setCart(Cart::fresh());
        QVERIFY(Query(till.shop.context->db(), u"CREATE TEMP TRIGGER penuh BEFORE INSERT ON main.drafts BEGIN SELECT RAISE(ABORT, 'penuh'); END"_s).ok());
        for (const char *key : {"mi", "minyak", "teh"})
            till.add(key);
        bool opened = false;
        QTimer::singleShot(100, qApp, [&] {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                opened = true;
                dialog->reject();
            }
        });
        till.shortcut(Qt::Key_F7); // masih penuh: tidak ada yang dibuka
        QTest::qWait(150);
        QVERIFY(!opened);
        QCOMPARE(till.lines().size(), 3);
        QVERIFY(Query(till.shop.context->db(), u"DROP TRIGGER penuh"_s).ok());
        whenDialog([](Dialog *d) { clickOn(find<Button>(d, u"held.open.0"_s)); });
        till.shortcut(Qt::Key_F7);
        QCOMPARE(till.lines().size(), 1); // punya pembeli B
        const auto held = till.shop.context->drafts().held();
        QCOMPARE(held.size(), 1);
        QCOMPARE(held.first().cart.lines.size(), 3);
    }

    // Ditahan untuk kedua kalinya: nama yang dulu sudah terisi.
    void tahanLagi_namanyaMasihAda()
    {
        Till till;
        till.add("mi");
        whenDialog([](Dialog *d) {
            typeInto(find<QLineEdit>(d, u"hold.label"_s), u"Bu Ani"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        till.shortcut(Qt::Key_F6);
        whenDialog([](Dialog *d) { clickOn(find<Button>(d, u"held.open.0"_s)); });
        till.shortcut(Qt::Key_F7);
        QString offered;
        whenDialog([&](Dialog *d) {
            offered = find<QLineEdit>(d, u"hold.label"_s)->text();
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        till.shortcut(Qt::Key_F6);
        QCOMPARE(offered, u"Bu Ani"_s);
        QCOMPARE(till.shop.context->drafts().held().first().cart.label, u"Bu Ani"_s);
    }

    void keranjangTerkunciSaatMembayar()
    {
        Till till;
        till.add("mi");
        till.add("minyak");
        till.shortcut(Qt::Key_F12);
        till.get<Segmented>("pay.method")->button(0)->setFocus();
        bool dialogOpened = false;
        QTimer watch; // menutup dialog yang tidak seharusnya terbuka, supaya tes ini gagal dan tidak macet
        connect(&watch, &QTimer::timeout, this, [&] {
            if (auto *dialog = QApplication::activeModalWidget()) {
                dialogOpened = true;
                dialog->close();
            }
        });
        watch.start(5);
        for (const auto key : {Qt::Key_F3, Qt::Key_F4, Qt::Key_F6, Qt::Key_F7, Qt::Key_Delete}) {
            till.shortcut(key);
            QVERIFY(till.paying());
        }
        QVERIFY(!dialogOpened);
        QCOMPARE(till.lines().size(), 2);
        QCOMPARE(till.screen->cart().discount, 0);
    }

    void keranjangKosong_menyebutF1()
    {
        Till till;
        QVERIFY(visibleTexts(&till.window).join(u'\n').contains(u"Tekan F1 untuk melihat pintasan."_s));
    }
};

KS_UI_TEST_MAIN(TstShortcuts)
#include "tst_shortcuts.moc"
