#include "app/receipt/receiptpainter.h"
#include "app/receipt/receiptprinter.h"
#include "app/receipt/windowsprinting.h"
#include "uisupport.h"

#include <QElapsedTimer>
#include <QSignalSpy>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

const ReceiptSettings kPrinter{u"POS-58"_s, 58, true};

QList<std::optional<Error>> errorsOf(const QSignalSpy &spy)
{
    QList<std::optional<Error>> list;
    for (const auto &arguments : spy)
        list << arguments[1].value<std::optional<Error>>();
    return list;
}

} // namespace

class TstPrinting : public QObject
{
    Q_OBJECT
private slots:
    void printerBelumDipilih()
    {
        ReceiptPrinter printer;
        QSignalSpy finished(&printer, &ReceiptPrinter::finished);
        printer.print(sampleReceipt(), {QString(), 58, true});
        QTRY_COMPARE(finished.size(), 1);
        QCOMPARE(finished[0][0].toLongLong(), sampleReceipt().saleId);
        QCOMPARE(errorsOf(finished)[0]->code, ErrorCode::PrinterNotSet);
    }

    void printerHilang() // bertanya ke Windows sungguhan; printernya memang tidak ada
    {
        ReceiptPrinter printer;
        QSignalSpy finished(&printer, &ReceiptPrinter::finished);
        printer.print(sampleReceipt(), {u"Printer Lama"_s, 58, true});
        QTRY_COMPARE(finished.size(), 1);
        const auto error = errorsOf(finished)[0];
        QCOMPARE(error->code, ErrorCode::PrinterMissing);
        QCOMPARE(error->args, QStringList{u"Printer Lama"_s});
        QCOMPARE(errorText(*error), u"Printer Printer Lama tidak ditemukan. Pilih printer di Pengaturan."_s);
    }

    void printerLambat_tidakMenahanDanBerurutan()
    {
        ReceiptPrinter printer;
        printer.setSender([](const ReceiptPainter &, const QString &) {
            QThread::msleep(150);
            return std::optional<Error>();
        });
        QSignalSpy finished(&printer, &ReceiptPrinter::finished);
        QElapsedTimer timer;
        timer.start();
        for (const qint64 id : {1, 2, 3}) {
            auto receipt = sampleReceipt();
            receipt.saleId = id;
            printer.print(receipt, kPrinter);
        }
        QVERIFY(timer.elapsed() < 100);
        QTRY_COMPARE(finished.size(), 3);
        QCOMPARE(finished[0][0].toInt(), 1);
        QCOMPARE(finished[1][0].toInt(), 2);
        QCOMPARE(finished[2][0].toInt(), 3);
    }

    void aplikasiDitutup_antreannyaTetapDicetak()
    {
        std::atomic_int sent = 0;
        {
            ReceiptPrinter printer;
            printer.setSender([&sent](const ReceiptPainter &, const QString &) {
                QThread::msleep(50);
                ++sent;
                return std::optional<Error>();
            });
            printer.print(sampleReceipt(), kPrinter);
            printer.print(sampleReceipt(), kPrinter);
        }
        QCOMPARE(sent.load(), 2);
    }

    void pilihKertasDriver()
    {
        const QList<DriverPage> roll{{1, {58, 210}}, {2, {58, 3276}}, {3, {80, 297}}};
        QCOMPARE(chooseDriverPage(roll, 58, 130)->id, 1);
        QCOMPARE(chooseDriverPage(roll, 58, 400)->id, 2);
        QCOMPARE(chooseDriverPage(roll, 58, 5000)->id, 2); // yang terpanjang, sisanya di halaman berikutnya
        QCOMPARE(chooseDriverPage(roll, 80, 100)->id, 3);
        QCOMPARE(chooseDriverPage({{7, {210, 297}}}, 58, 130)->id, 7);               // printer biasa
        QCOMPARE(chooseDriverPage({{4, {44, 210}}, {5, {80, 297}}}, 58, 130)->id, 5); // 44 mm terlalu sempit untuk isinya
        QCOMPARE(chooseDriverPage({{6, {48, 210}}, {5, {80, 297}}}, 58, 130)->id, 6); // driver yang menulis lebar area cetaknya
        QVERIFY(!chooseDriverPage({}, 58, 130));
        // Rolnya 58 mm. Kertas 80 mm yang lebih panjang tidak dipilih, karena sebagian struknya jatuh di luar kertas.
        QCOMPARE(chooseDriverPage({{1, {58, 210}}, {3, {80, 3276}}}, 58, 400)->id, 1);
    }

    void statusAntrean_dinilai()
    {
        QCOMPARE(judgeJob(0, 0, 0), JobState::Waiting);
        QCOMPARE(judgeJob(0x0008 | 0x0010, 0, 0), JobState::Waiting);  // masuk antrean, sedang mencetak
        QCOMPARE(judgeJob(0x0080, 0, 0), JobState::Done);               // tercetak
        QCOMPARE(judgeJob(0x1000, 0, 0), JobState::Done);               // selesai
        QCOMPARE(judgeJob(0x0010 | 0x0002, 0, 0), JobState::Trouble);  // galat
        QCOMPARE(judgeJob(0x0020, 0, 0), JobState::Trouble);           // offline
        QCOMPARE(judgeJob(0x0040, 0, 0), JobState::Trouble);           // kertas habis
        QCOMPARE(judgeJob(0x0010, 0x0010, 0), JobState::Trouble);     // printernya bilang kertas habis
        QCOMPARE(judgeJob(0x0010, 0x400000, 0), JobState::Trouble);   // tutupnya terbuka
        QCOMPARE(judgeJob(0x0010, 0, 0x0400), JobState::Trouble);     // dianggap offline oleh Windows
    }
};

KS_UI_TEST_MAIN(TstPrinting)
#include "tst_printing.moc"
