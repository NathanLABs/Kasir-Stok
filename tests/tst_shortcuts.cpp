#include "till.h"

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
