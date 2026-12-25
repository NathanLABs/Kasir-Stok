#include "app/scanner.h"
#include "till.h"

#include <QSignalSpy>

using namespace ks;
using namespace Qt::StringLiterals;
using Verdict = ScanDetector::Verdict;

class TstScanner : public QObject
{
    Q_OBJECT
private slots:
    // --- mengenali scan, hanya dari waktunya

    void scanCepat_dikenali()
    {
        ScanDetector d;
        const auto code = u"8992753101001"_s;
        qint64 t = 1000;
        for (int i = 0; i < code.size(); ++i)
            QCOMPARE(d.key(code[i], t += 5), i == 0 ? Verdict::Pass : Verdict::Swallow);
        QCOMPARE(d.end(t += 5), Verdict::Scan);
        QCOMPARE(d.code(), code);
        QCOMPARE(d.expire(t + 1000), QString()); // tidak ada yang tersisa untuk diketik
    }

    void ketikanManusia_lewat()
    {
        ScanDetector d;
        qint64 t = 1000;
        for (const QChar c : u"150000"_s)
            QCOMPARE(d.key(c, t += 80), Verdict::Pass);
        QCOMPARE(d.end(t += 80), Verdict::Pass);
        QCOMPARE(d.expire(t), QString());
    }

    void ketikanCepatTanpaEnter_dikembalikan()
    {
        ScanDetector d;
        QCOMPARE(d.key(u'a', 1000), Verdict::Pass);
        QCOMPARE(d.key(u'b', 1020), Verdict::Swallow);
        QCOMPARE(d.key(u'c', 1040), Verdict::Swallow);
        QCOMPARE(d.expire(1140), QString()); // Enter masih mungkin datang
        QCOMPARE(d.expire(1141), u"abc"_s);
        QCOMPARE(d.expire(2000), QString()); // hanya sekali
    }

    void batasWaktu()
    {
        ScanDetector d;
        qint64 t = 1000;
        for (const QChar c : u"1234"_s)
            (void)d.key(c, t += 35);
        QCOMPARE(d.end(t + 100), Verdict::Scan);

        ScanDetector lateEnter;
        t = 1000;
        for (const QChar c : u"1234"_s)
            (void)lateEnter.key(c, t += 5);
        QCOMPARE(lateEnter.end(t + 101), Verdict::Pass);
        QCOMPARE(lateEnter.expire(t + 101), u"1234"_s);

        ScanDetector tooShort;
        t = 1000;
        for (const QChar c : u"123"_s)
            (void)tooShort.key(c, t += 5);
        QCOMPARE(tooShort.end(t += 5), Verdict::Pass);
        QCOMPARE(tooShort.expire(t), u"123"_s);

        ScanDetector gap;
        (void)gap.key(u'1', 1000);
        QCOMPARE(gap.key(u'2', 1036), Verdict::Pass);
    }

    // Scanner bisa tersendat sekali di tengah kode, atau memang sedikit lebih lambat dari batasnya.
    void jedaDiTengah_kodenyaUtuh()
    {
        const auto code = u"8990000001210"_s;
        for (int pause = 1; pause < code.size(); ++pause) {
            ScanDetector d;
            qint64 ms = 1000;
            for (int i = 0; i < code.size(); ++i) {
                ms += i == pause ? 47 : 12;
                (void)d.key(code[i], ms);
                (void)d.expire(ms);
            }
            QVERIFY2(d.end(ms + 12) == ScanDetector::Verdict::Scan, qPrintable(u"jeda sebelum angka ke-%1"_s.arg(pause + 1)));
            QCOMPARE(d.code(), code);
        }
    }

    void ketikanSebelumScan_bukanBagianKodenya()
    {
        ScanDetector d;
        QCOMPARE(d.key(u'k', 1000), ScanDetector::Verdict::Pass);
        QCOMPARE(d.key(u'o', 1090), ScanDetector::Verdict::Pass); // orang yang mengetik cepat
        qint64 ms = 1300;
        for (const QChar c : u"89901"_s)
            (void)d.key(c, ms += 10);
        QCOMPARE(d.end(ms + 10), ScanDetector::Verdict::Scan);
        QCOMPARE(d.code(), u"89901"_s);
    }

    void ketikanCepatOrang_bukanScan()
    {
        ScanDetector d;
        qint64 ms = 1000;
        for (const QChar c : u"indomie goreng"_s)
            QCOMPARE(d.key(c, ms += 60), ScanDetector::Verdict::Pass);
        QCOMPARE(d.end(ms + 60), ScanDetector::Verdict::Pass);
    }

    void pasanganCepatLaluLambat_urutannyaTetap()
    {
        ScanDetector d;
        QCOMPARE(d.key(u'0', 1000), Verdict::Pass);
        QCOMPARE(d.key(u'0', 1010), Verdict::Swallow);
        QCOMPARE(d.key(u'5', 1090), Verdict::Pass);
        QCOMPARE(d.expire(1090), u"00"_s); // ditulis lebih dulu, sebelum angka 5
    }

    void akhiranGanda_ditelan() // scanner yang mengirim CR lalu LF
    {
        ScanDetector d;
        qint64 t = 1000;
        for (const QChar c : u"12345"_s)
            (void)d.key(c, t += 5);
        QCOMPARE(d.end(t += 5), Verdict::Scan);
        QCOMPARE(d.end(t += 5), Verdict::Swallow);
        QCOMPARE(d.end(t += 400), Verdict::Pass); // Enter dari kasir setelahnya tetap berlaku
    }

    // --- di layar Kasir

    void scan_tanpaFokusDiPencarian()
    {
        Till till;
        till.add("minyak");
        auto *pay = till.get<Button>("cart.pay");
        pay->setFocus();
        till.scan(till.barcode("mi"));
        QCOMPARE(till.lines().size(), 2);
        QCOMPARE(till.lines()[1].itemId, till.shop.id("mi"));
        QVERIFY(!till.paying()); // Enter dari scanner tidak menekan tombol Bayar
        QVERIFY(till.search->text().isEmpty());
    }

    void scan_tombolTabSebagaiAkhiran()
    {
        Till till;
        till.scan(till.barcode("mi"), Qt::Key_Tab);
        QCOMPARE(till.lines().size(), 1);
        QVERIFY(till.search->hasFocus()); // Tab dari scanner tidak memindahkan fokus
    }

    void scan_saatMembayar_diabaikan()
    {
        Till till;
        till.add("minyak");
        till.shortcut(Qt::Key_F12);
        till.human(u"150000"_s);
        auto *received = till.get<MoneyEdit>("pay.received");
        QCOMPARE(received->text(), u"150.000"_s);
        till.scan(till.barcode("mi"));
        QCOMPARE(received->text(), u"150.000"_s);
        QCOMPARE(till.sales(), 0);
        QVERIFY(till.paying());
        QCOMPARE(till.lines().size(), 1);
        QCOMPARE(toastText(&till.window), u"Selesaikan pembayaran dulu sebelum scan barang lain."_s);
        QCOMPARE(till.shop.beeps, QList{Beep::Fail});
    }

    // Jeda antarhurufnya terlalu lama untuk dikenali sebagai scan, jadi sampai ke layar sebagai ketikan.
    void scannerLambat_saatMembayar_tidakMenyimpan()
    {
        for (const auto method : {Qt::Key_1, Qt::Key_2, Qt::Key_3}) {
            Till till;
            till.add("minyak");
            till.shortcut(Qt::Key_F12);
            till.shortcut(method, Qt::ControlModifier);
            till.type(till.barcode("mi"), 60);
            till.press(Qt::Key_Return, u"\r"_s, 60);
            QCOMPARE(till.sales(), 0);
            QVERIFY(!till.get<Button>("done.new")->isVisible());
        }
    }

    // Kasir lupa bahwa pembayarannya masih terbuka: mengetik nama barang, melihat raknya sebentar, lalu Enter.
    void scanTersendat_data()
    {
        QTest::addColumn<int>("pause");
        for (const int pause : {1, 2, 3, 5, 9, 10, 12})
            QTest::addRow("jeda sebelum angka ke-%d", pause + 1) << pause;
    }

    // Satu jeda di tengah scan dulu membuat hanya ujung kodenya yang terbaca.
    void scanTersendat()
    {
        QFETCH(int, pause);
        Till till;
        const auto code = till.barcode("minyak");
        // Toko ini juga punya kode pendek sendiri, sama dengan ujung barcode minyak.
        const auto kerupuk = till.shop.item("kerupuk");
        auto units = kerupuk.units;
        units[0].barcode = code.last(4);
        QVERIFY(till.shop.context->catalog().saveItem({kerupuk.id, kerupuk.name, kerupuk.categoryId, kerupuk.kind, kerupuk.lowQty, units},
                                                      {till.shop.owner().id}).ok());
        const auto scan = [&] {
            till.now += 500;
            for (int i = 0; i < code.size(); ++i)
                till.press(code[i].unicode(), code[i], i == pause ? 47 : 12);
            till.press(Qt::Key_Return, u"\r"_s, 12);
        };
        scan();
        QCOMPARE(till.lines().size(), 1);
        QCOMPARE(till.lines().first().itemId, till.shop.id("minyak"));
        QCOMPARE(till.search->text(), QString());
        QCOMPARE(till.shop.beeps, QList<Beep>{Beep::Ok});

        // Di layar bayar tidak ada yang terisi dan tidak ada yang tersimpan.
        till.shortcut(Qt::Key_F12);
        scan();
        QCOMPARE(till.get<MoneyEdit>("pay.received")->text(), QString());
        QCOMPARE(till.sales(), 0);
    }

    void ketikNamaBarang_saatMembayar_tidakMenyelesaikan()
    {
        for (const auto method : {Qt::Key_1, Qt::Key_2, Qt::Key_3}) {
            Till till;
            till.add("minyak");
            till.shortcut(Qt::Key_F12);
            till.shortcut(method, Qt::ControlModifier);
            till.human(u"gula pasir"_s);
            QTest::qWait(350);
            till.press(Qt::Key_Return, u"\r"_s, 350);
            QCOMPARE(till.sales(), 0);
            QCOMPARE(toastText(&till.window), u"Pembayarannya belum selesai. Untuk menambah barang, tekan Esc dulu."_s);
            QTest::qWait(350);
            till.press(Qt::Key_Return, u"\r"_s, 350, true); // jarinya masih menekan Enter yang sama
            QCOMPARE(till.sales(), 0);
            till.press(Qt::Key_Return, u"\r"_s, 350); // yang ini disengaja
            QCOMPARE(till.sales(), 1);
        }
    }

    // Scanner tersenggol selagi menunggu QRIS. Angka pertamanya milik scanner, jadi Enter sesudahnya memang persetujuan.
    void scanTersenggol_saatMembayar_enterBerikutnyaBerlaku()
    {
        for (const auto method : {Qt::Key_1, Qt::Key_2, Qt::Key_3}) {
            Till till;
            till.add("minyak");
            till.shortcut(Qt::Key_F12);
            till.shortcut(method, Qt::ControlModifier);
            till.scan(till.barcode("mi"));
            QCOMPARE(toastText(&till.window), u"Selesaikan pembayaran dulu sebelum scan barang lain."_s);
            QCOMPARE(till.sales(), 0);
            till.press(Qt::Key_Return, u"\r"_s, 5000);
            QCOMPARE(till.sales(), 1);
        }
    }

    // Huruf yang nyasar sebelum jumlah uangnya tidak menghalangi. Yang diketik terakhir yang menentukan.
    void ketikHurufLaluUang_tetapBisaDiselesaikan()
    {
        Till till;
        till.add("minyak");
        till.shortcut(Qt::Key_F12);
        till.human(u"rp50000"_s);
        till.press(Qt::Key_Return, u"\r"_s, 200);
        QCOMPARE(till.sales(), 1);
        QCOMPARE(till.get<QLabel>("done.change")->text(), u"Rp28.000"_s);
    }

    // Angkanya tersorot setelah tombol uang diklik. Huruf yang nyasar tidak menghapusnya menjadi uang pas.
    void hurufNyasar_uangnyaTetap()
    {
        Till till;
        till.add("minyak");
        till.shortcut(Qt::Key_F12);
        clickOn(till.get<Button>("pay.quick.2"));
        auto *received = till.get<MoneyEdit>("pay.received");
        const auto money = received->text();
        QVERIFY(received->value() > 22'000);
        till.human(u"k"_s);
        QCOMPARE(received->text(), money);
        till.human(u"25000"_s); // angka tetap menggantikan
        QCOMPARE(received->text(), u"25.000"_s);
    }

    // Uangnya sudah diketik, lalu pembeli menambah barang.
    void ketikUangLaluNama_tidakMenyelesaikan()
    {
        Till till;
        till.add("minyak");
        till.shortcut(Qt::Key_F12);
        till.human(u"50000"_s);
        till.human(u"telur"_s);
        QTest::qWait(350);
        till.press(Qt::Key_Return, u"\r"_s, 350);
        QCOMPARE(till.sales(), 0);
        QCOMPARE(till.get<MoneyEdit>("pay.received")->text(), u"50.000"_s);
        clickOn(till.get<Button>("pay.finish")); // tombolnya tetap bisa diklik
        QCOMPARE(till.sales(), 1);
    }

    // Di Riwayat, Enter dari scanner tidak boleh menekan tombol yang sedang aktif.
    void scan_diRiwayat_tidakMembatalkan()
    {
        Till till(true);
        till.add("minyak");
        till.shortcut(Qt::Key_F12);
        till.shortcut(Qt::Key_Return);
        till.window.go(Page::History);
        till.get<Button>("history.void")->setFocus();
        till.scan(till.barcode("mi"));
        QVERIFY(!QApplication::activeModalWidget());
        QCOMPARE(toastText(&till.window), u"Scan barang hanya di layar Kasir, Barang, dan Stok."_s);
        whenDialog([&](Dialog *dialog) {
            till.target = dialog->windowHandle();
            till.scan(till.barcode("mi"));
            QVERIFY(dialog->isVisible());
            dialog->reject();
        });
        till.shortcut(Qt::Key_Return); // tombolnya sendiri tetap bekerja
        QCOMPARE(till.sales(), 1);
        till.target = nullptr;
        till.window.go(Page::Settings);
        auto *name = till.get<QLineEdit>("shop.name");
        name->setFocus();
        till.scan(till.barcode("mi"));
        QCOMPARE(name->text(), u"Toko Berkah"_s);
    }

    void scanDenganDuaEnter_saatMembayar_tidakMenyimpan()
    {
        Till till;
        till.add("minyak");
        till.shortcut(Qt::Key_F12);
        till.scan(till.barcode("mi"));
        till.press(Qt::Key_Return, u"\r"_s, 5);
        QCOMPARE(till.sales(), 0);
        QVERIFY(till.paying());
    }

    void scan_saatKembalianTampil_mulaiTransaksiBaru()
    {
        for (const int pause : {0, 700}) { // langsung, dan setelah kembaliannya dibaca
            Till till;
            till.add("minyak");
            till.shortcut(Qt::Key_F12);
            till.shortcut(Qt::Key_Return);
            QCOMPARE(till.sales(), 1);
            QTest::qWait(pause);
            till.scan(till.barcode("mi"));
            QCOMPARE(till.lines().size(), 1);
            QCOMPARE(till.lines()[0].itemId, till.shop.id("mi"));
            QVERIFY(till.get<Button>("cart.pay")->isVisible());
            QCOMPARE(till.search->text(), QString()); // angka pertamanya tidak tertinggal
            till.press(Qt::Key_Return, u"\r"_s, 900);
            QCOMPARE(till.lines().size(), 1);
        }
    }

    // Kasir sudah mengetik begitu transaksinya selesai, dan dua huruf pertamanya hampir bersamaan.
    void ketik_saatKembalianTampil_hurufnyaLengkap()
    {
        Till till;
        till.add("sabun");
        till.shortcut(Qt::Key_F12);
        till.shortcut(Qt::Key_Return);
        till.press(Qt::Key_G, u"g"_s, 100);
        till.press(Qt::Key_U, u"u"_s, 25);
        till.press(Qt::Key_L, u"l"_s, 90);
        till.press(Qt::Key_A, u"a"_s, 90);
        QTest::qWait(150);
        QCOMPARE(till.search->text(), u"gula"_s);
        QVERIFY(till.get<QLabel>("done.change")->isVisible()); // kembaliannya masih terbaca sampai barangnya dipilih
        till.press(Qt::Key_Escape, {}, 300);
        QVERIFY(till.get<Button>("cart.pay")->isVisible());
    }

    // Hasil pencarian diklik, lalu barang berikutnya di-scan. Enter sesudahnya tidak menambah yang tadi lagi.
    void scan_setelahMengklikHasilPencarian()
    {
        Till till;
        till.human(u"kopi"_s);
        auto *rack = till.get<RackView>("cashier.rack");
        clickAt(rack->viewport()->mapToGlobal(rack->tileRect(till.shop.id("kopi")).center()));
        till.scan(till.barcode("mi"));
        QCOMPARE(till.lines().size(), 2);
        QCOMPARE(till.search->text(), QString());
        till.press(Qt::Key_Return, u"\r"_s, 900);
        QCOMPARE(till.lines().size(), 2);
        QCOMPARE(till.lines()[0].qty, 1000);
        QCOMPARE(till.lines()[1].qty, 1000);
    }

    void scan_saatDialogTerbuka_diabaikan()
    {
        Till till;
        whenDialog([&](Dialog *dialog) {
            till.target = dialog->windowHandle();
            auto *qty = find<QtyEdit>(dialog, u"qty.value"_s);
            till.human(u"0,5"_s);
            till.scan(till.barcode("mi"));
            QCOMPARE(qty->text(), u"0,5"_s);
            QVERIFY(dialog->isVisible());
            QCOMPARE(toastText(&till.window), u"Selesaikan isian ini dulu sebelum scan barang lain."_s);
            dialog->reject();
        });
        till.add("telur");
        QVERIFY(till.lines().isEmpty());
    }

    void scanLagi_menambah()
    {
        Till till;
        till.scan(till.barcode("mi"));
        till.scan(till.barcode("mi"));
        QCOMPARE(till.lines().size(), 1);
        QCOMPARE(till.lines()[0].qty, 2000);
        QCOMPARE(till.shop.beeps, (QList{Beep::Ok, Beep::Ok}));
    }

    void scanDus()
    {
        Till till;
        till.scan(till.barcode("mi", 1));
        QCOMPARE(till.lines().size(), 1);
        QCOMPARE(till.lines()[0].unitId, till.shop.item("mi").units[1].id);
        QCOMPARE(till.get<QLabel>("cart.total")->text(), u"Rp128.000"_s);
    }

    void scan_ketikanDiPencarianTidakHilang()
    {
        Till till;
        till.human(u"ber"_s);
        QCOMPARE(till.search->text(), u"ber"_s);
        till.scan(till.barcode("mi"));
        QCOMPARE(till.lines().size(), 1);
        QCOMPARE(till.search->text(), u"ber"_s);
        till.human(u"as"_s);
        QCOMPARE(till.search->text(), u"beras"_s);
    }

    void ketikanCepat_kembaliKeKolomnya()
    {
        Till till;
        till.human(u"mi "_s);
        till.type(u"gor"_s, 20);
        QTRY_COMPARE_WITH_TIMEOUT(till.search->text(), u"mi gor"_s, 1000);

        // Dua angka yang hampir bersamaan, lalu angka berikutnya. Isian uang tetap menulis titiknya sendiri.
        till.search->clear();
        till.add("minyak");
        till.shortcut(Qt::Key_F12);
        till.human(u"25"_s);
        till.type(u"00"_s, 200);
        till.press(Qt::Key_0, u"0"_s, 10);
        till.press(Qt::Key_0, u"0"_s, 200);
        QCOMPARE(till.get<MoneyEdit>("pay.received")->text(), u"250.000"_s);
    }

    void ketikanCepatLaluHapus_urutannyaTetap()
    {
        Till till;
        till.type(u"ab"_s, 20);
        till.press(Qt::Key_Backspace, u"\b"_s, 20);
        QCOMPARE(till.search->text(), u"a"_s);
    }

    void tombolDitahan_bukanScan()
    {
        Till till;
        till.press(Qt::Key_0, u"0"_s, 500);
        for (int i = 0; i < 5; ++i)
            till.press(Qt::Key_0, u"0"_s, 30, true);
        QCOMPARE(till.search->text(), u"000000"_s);
    }

    void terkunci_scanTidakMengubahKeranjang()
    {
        Till till;
        till.window.lock();
        till.scan(till.barcode("mi"));
        QVERIFY(till.lines().isEmpty());
        QVERIFY(till.shop.beeps.isEmpty());
    }

    // Scan tanpa melihat layar tidak dihitung sebagai PIN yang salah.
    void scan_diLayarPin_bukanPercobaan()
    {
        Till till;
        till.window.lock();
        for (int i = 0; i < 6; ++i)
            till.scan(till.barcode("mi"));
        auto &auth = till.shop.context->auth();
        for (const auto &user : auth.users())
            QCOMPARE(auth.lockedSeconds(user.id), 0);
        QCOMPARE(till.get<QLabel>("login.message")->text(), u"Masukkan PIN dulu sebelum scan barang."_s);
        till.human(u"1111"_s);
        till.press(Qt::Key_Return, u"\r"_s, 120);
        QCOMPARE(till.get<QLabel>("login.message")->text(), u"PIN salah. Sisa 4 percobaan."_s); // yang ini memang dihitung
        till.human(u"5678"_s);
        till.press(Qt::Key_Return, u"\r"_s, 120);
        QVERIFY(till.shop.context->user.has_value());
        QCOMPARE(till.shop.context->user->name, u"Rina"_s);
    }

    void barcodeTakDikenal_kasir()
    {
        Till till;
        till.scan(u"8991234567890"_s);
        QVERIFY(till.lines().isEmpty());
        QCOMPARE(till.shop.beeps, QList{Beep::Fail});
        const auto texts = visibleTexts(&till.window);
        QVERIFY(texts.contains(u"Barcode 8991234567890 belum terdaftar"_s));
        QVERIFY(texts.contains(u"Minta Pemilik menambah barang ini."_s));
        QVERIFY(!texts.contains(u"Tambah barang ini"_s));

        till.scan(till.barcode("mi")); // langsung bisa lanjut
        QCOMPARE(till.lines().size(), 1);
        QVERIFY(till.search->text().isEmpty());
        QVERIFY(find<RackView>(&till.window, u"cashier.rack"_s)->isVisible());
    }

    void barcodeTakDikenal_pemilik()
    {
        Till till(true);
        QSignalSpy wanted(till.screen, &CashierScreen::addItemRequested);
        till.scan(u"8991234567890"_s);
        clickOn(find<Button>(till.screen, u"empty.action"_s));
        QCOMPARE(wanted.size(), 1);
        QCOMPARE(wanted[0][0].toString(), u"8991234567890"_s);
        QCOMPARE(till.window.current(), Page::Items);
    }

    void barcodeDiketikSendiri_samaDenganScan()
    {
        Till till;
        typeInto(till.search, u"8991234567890"_s);
        till.shortcut(Qt::Key_Return);
        QVERIFY(visibleTexts(&till.window).contains(u"Barcode 8991234567890 belum terdaftar"_s));
        typeInto(till.search, u"kopi luwak"_s);
        QVERIFY(visibleTexts(&till.window).contains(u"\"kopi luwak\" tidak ketemu"_s));
    }

    void rakKosong_diToko_baru()
    {
        UiShop shop(UiShop::Fill::People);
        shop.context->user = shop.cashier();
        CashierScreen screen(*shop.context);
        screen.resize(1262, 688);
        screen.show();
        screen.refresh();
        QVERIFY(visibleTexts(&screen).contains(u"Belum ada barang"_s));
    }

    void barcodeArsip()
    {
        Till till;
        const auto kapas = till.shop.context->catalog().saveItem(
            {{}, u"Kapas"_s, till.shop.item("sabun").categoryId, SellKind::Count, 0, {ItemUnit{0, u"pcs"_s, 1000, true, 5000, u"8990000099999"_s}}},
            {till.shop.owner().id, till.shop.owner().id});
        QVERIFY(kapas.ok());
        QVERIFY(till.shop.context->catalog().setArchived(kapas.value(), true, {till.shop.owner().id, till.shop.owner().id}).ok());
        till.scan(u"8990000099999"_s);
        QVERIFY(till.lines().isEmpty());
        QCOMPARE(toastText(&till.window), u"Kapas sudah diarsipkan."_s);
        QCOMPARE(till.shop.beeps, QList{Beep::Fail});
    }

    void stokHabisAtauKurang_bunyiGagal()
    {
        Till till;
        till.add("wafer"); // stoknya 3
        till.scan(till.barcode("wafer"));
        till.scan(till.barcode("wafer"));
        QCOMPARE(till.shop.beeps, (QList{Beep::Ok, Beep::Ok}));
        till.scan(till.barcode("wafer"));
        QCOMPARE(till.shop.beeps.last(), Beep::Fail);
        QCOMPARE(till.lines()[0].qty, 3000);
    }

    // --- bunyi

    void bunyi_bisaDimatikan()
    {
        Till till;
        auto settings = till.shop.context->settings().cashier();
        settings.sound = false;
        QVERIFY(till.shop.context->settings().setCashier(settings).ok());
        till.scan(till.barcode("mi"));
        till.scan(u"8991234567890"_s);
        QCOMPARE(till.lines().size(), 1);
        QVERIFY(till.shop.beeps.isEmpty());
    }
};

KS_UI_TEST_MAIN(TstScanner)
#include "tst_scanner.moc"
