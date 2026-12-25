#include "app/receipt/receiptpainter.h"
#include "app/receipt/receiptprinter.h"
#include "app/receipt/shiftslip.h"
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

    void printerHilang()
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
        printer.setSender([](const PaperPainter &, const QString &) {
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
            printer.setSender([&sent](const PaperPainter &, const QString &) {
                QThread::msleep(50);
                ++sent;
                return std::optional<Error>();
            });
            printer.print(sampleReceipt(), kPrinter);
            printer.print(sampleReceipt(), kPrinter);
        }
        QCOMPARE(sent.load(), 2);
    }

    void slip_bergantianDenganStruk()
    {
        const ShiftSlip slip({u"Toko Berkah"_s}, {}, {}, {}, 58);
        ReceiptPrinter printer;
        QStringList sent;
        printer.setSender([&sent](const PaperPainter &paper, const QString &) {
            sent << paper.title();
            return sent.size() == 2 ? std::optional(Error{ErrorCode::PrintFailed}) : std::nullopt;
        });
        QSignalSpy receipts(&printer, &ReceiptPrinter::finished);
        QList<std::optional<Error>> slips;
        connect(&printer, &ReceiptPrinter::slipFinished, this, [&](const std::optional<Error> &error) { slips << error; });
        printer.print(sampleReceipt(), kPrinter);
        printer.printSlip(slip, kPrinter);
        printer.printSlip(slip, {QString(), 58, true});
        QTRY_COMPARE(slips.size(), 2);
        QCOMPARE(receipts.size(), 1);
        QCOMPARE(sent, (QStringList{u"Struk 0047"_s, u"Tutup kasir"_s}));
        QCOMPARE(slips[0]->code, ErrorCode::PrinterNotSet);
        QCOMPARE(slips[1]->code, ErrorCode::PrintFailed);
    }

    void pilihKertasDriver()
    {
        const QList<DriverPage> roll{{1, {58, 210}}, {2, {58, 3276}}, {3, {80, 297}}};
        QCOMPARE(chooseDriverPage(roll, 58, 130)->id, 1);
        QCOMPARE(chooseDriverPage(roll, 58, 400)->id, 2);
        QCOMPARE(chooseDriverPage(roll, 58, 5000)->id, 2);
        QCOMPARE(chooseDriverPage(roll, 80, 100)->id, 3);
        QCOMPARE(chooseDriverPage({{7, {210, 297}}}, 58, 130)->id, 7);
        QCOMPARE(chooseDriverPage({{4, {44, 210}}, {5, {80, 297}}}, 58, 130)->id, 5);
        QCOMPARE(chooseDriverPage({{6, {48, 210}}, {5, {80, 297}}}, 58, 130)->id, 6);
        QVERIFY(!chooseDriverPage({}, 58, 130));
        QCOMPARE(chooseDriverPage({{1, {58, 210}}, {3, {80, 3276}}}, 58, 400)->id, 1);
    }

    void statusAntrean_dinilai()
    {
        QCOMPARE(judgeJob(0, 0, 0), JobState::Waiting);
        QCOMPARE(judgeJob(0x0008 | 0x0010, 0, 0), JobState::Waiting);
        QCOMPARE(judgeJob(0x0080, 0, 0), JobState::Done);
        QCOMPARE(judgeJob(0x1000, 0, 0), JobState::Done);
        QCOMPARE(judgeJob(0x0010 | 0x0002, 0, 0), JobState::Trouble);
        QCOMPARE(judgeJob(0x0020, 0, 0), JobState::Trouble);
        QCOMPARE(judgeJob(0x0040, 0, 0), JobState::Trouble);
        QCOMPARE(judgeJob(0x0010, 0x0010, 0), JobState::Trouble);
        QCOMPARE(judgeJob(0x0010, 0x400000, 0), JobState::Trouble);
        QCOMPARE(judgeJob(0x0010, 0, 0x0400), JobState::Trouble);
    }
};

KS_UI_TEST_MAIN(TstPrinting)
#include "tst_printing.moc"
