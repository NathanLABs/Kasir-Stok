#include "till.h"

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

// Meja kasir dengan printer yang sudah dipilih.
struct PrintingTill : Till
{
    explicit PrintingTill(const ReceiptSettings &settings = {QStringLiteral("POS-58"), 58, true})
    {
        if (!shop.context->settings().setReceipt(settings).ok())
            qFatal("Pengaturan printer tidak tersimpan");
    }
    void sell()
    {
        add("minyak");
        shortcut(Qt::Key_F12);
        shortcut(Qt::Key_Return);
    }
    QString status() { return get<QLabel>("done.status")->text(); }
};

} // namespace

class TstUiPrinting : public QObject
{
    Q_OBJECT
private slots:
    void cetakOtomatis_setelahTersimpan()
    {
        PrintingTill till;
        till.add("minyak");
        till.shortcut(Qt::Key_F12);
        QCOMPARE(till.get<Button>("pay.finish")->label(), u"Terima dan cetak struk"_s);
        till.shortcut(Qt::Key_2, Qt::ControlModifier);
        QCOMPARE(till.get<Button>("pay.finish")->label(), u"Uang sudah masuk"_s);
        till.shortcut(Qt::Key_1, Qt::ControlModifier);
        QVERIFY(till.shop.printed.isEmpty());
        till.shortcut(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
        QCOMPARE(till.shop.printed.size(), 1);
        QCOMPARE(till.shop.printed[0].number, 1);
        QCOMPARE(till.shop.printed[0].lines[0].name, u"Minyak goreng 1 L"_s);
        QVERIFY(!till.shop.printed[0].copy);
        QTRY_COMPARE(till.status(), u"Struk sudah dicetak."_s);

        auto *again = till.get<Button>("done.reprint");
        QCOMPARE(again->label(), u"Cetak sekali lagi"_s);
        clickOn(again);
        QCOMPARE(till.shop.printed.size(), 2);
        QVERIFY(till.shop.printed[1].copy);
    }

    void gagalCetak_layarSelesai()
    {
        PrintingTill till;
        till.shop.printError = Error{ErrorCode::PrintFailed};
        till.sell();
        QCOMPARE(till.sales(), 1);
        QTRY_VERIFY(visibleTexts(&till.window).contains(u"Struk belum tercetak"_s));
        QCOMPARE(till.status(), u"Transaksinya sudah aman tersimpan. Cek kabel dan kertas printer, lalu cetak ulang."_s);
        QVERIFY(till.get<Button>("done.new")->hasFocus());

        auto *again = till.get<Button>("done.reprint");
        QCOMPARE(again->label(), u"Cetak ulang struk"_s);
        till.shop.printError.reset();
        clickOn(again);
        QCOMPARE(till.shop.printed.size(), 2);
        QVERIFY(!till.shop.printed[1].copy); // yang pertama tidak pernah keluar
        QTRY_COMPARE(till.status(), u"Struk sudah dicetak."_s);
        QVERIFY(!visibleTexts(&till.window).contains(u"Struk belum tercetak"_s));
        clickOn(again);
        QVERIFY(till.shop.printed[2].copy);
    }

    void printerDihapusDariWindows_namanyaDisebut()
    {
        PrintingTill till;
        till.shop.printError = Error{ErrorCode::PrinterMissing, {u"POS-58"_s}};
        till.sell();
        QCOMPARE(till.sales(), 1);
        QTRY_COMPARE(till.status(), u"Transaksinya sudah aman tersimpan. Printer POS-58 tidak ditemukan. Pilih printer di Pengaturan."_s);
    }

    void belumAdaPrinter_diberiTahu()
    {
        PrintingTill till({QString(), 58, true});
        till.add("minyak");
        till.shortcut(Qt::Key_F12);
        QCOMPARE(till.get<Button>("pay.finish")->label(), u"Terima uang"_s);
        till.shortcut(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
        QVERIFY(till.shop.printed.isEmpty());
        QCOMPARE(till.status(), u"Printer belum dipilih. Struk bisa dicetak nanti dari Riwayat."_s);
        QVERIFY(!till.get<Button>("done.reprint")->isVisible());
    }

    void cetakOtomatisMati_tombolBerubah()
    {
        PrintingTill till({u"POS-58"_s, 58, false});
        till.add("minyak");
        till.shortcut(Qt::Key_F12);
        QCOMPARE(till.get<Button>("pay.finish")->label(), u"Terima uang"_s);
        till.shortcut(Qt::Key_Return);
        QCOMPARE(till.sales(), 1);
        QVERIFY(till.shop.printed.isEmpty());
        QVERIFY(!till.get<QLabel>("done.status")->isVisible());

        auto *print = till.get<Button>("done.reprint"); // pembeli minta struk
        QCOMPARE(print->label(), u"Cetak struk"_s);
        clickOn(print);
        QCOMPARE(till.shop.printed.size(), 1);
        QVERIFY(!till.shop.printed[0].copy);
    }

    void gagalSetelahPindahTransaksi_adaPesan()
    {
        PrintingTill till;
        till.shop.printDelayMs = 300;
        till.shop.printError = Error{ErrorCode::PrintFailed};
        till.sell();
        till.scan(till.barcode("mi")); // pembeli berikutnya sudah dilayani
        QTRY_COMPARE(toastText(&till.window), u"Struk 0001 belum tercetak. Cetak ulang lewat Riwayat."_s);
        QCOMPARE(till.lines().size(), 1);
    }
};

KS_UI_TEST_MAIN(TstUiPrinting)
#include "tst_ui_printing.moc"
