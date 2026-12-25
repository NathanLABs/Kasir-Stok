#include "app/receipt/receiptpainter.h"
#include "paintrecorder.h"
#include "uisupport.h"

#include <QBuffer>
#include <QImage>
#include <QPainter>
#include <QRegularExpression>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

constexpr qreal kDots = 8; // printer thermal 203 dpi

PaintRecorder::Drawing record(const Receipt &receipt, int paper)
{
    PaintRecorder recorder;
    QPainter p(&recorder);
    ReceiptPainter(receipt, paper).paint(p, kDots);
    p.end();
    return recorder.drawing;
}

QImage render(const Receipt &receipt, int paper, bool smooth)
{
    const ReceiptPainter painter(receipt, paper);
    QImage image((painter.sizeMm() * kDots).toSize(), QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform, smooth);
    painter.paint(p, kDots);
    return image;
}

int grayPixels(const QImage &image)
{
    int count = 0;
    for (int y = 0; y < image.height(); ++y) {
        const auto *line = reinterpret_cast<const QRgb *>(image.constScanLine(y));
        for (int x = 0; x < image.width(); ++x) {
            const auto rgb = line[x] & 0xffffff;
            count += rgb != 0 && rgb != 0xffffff;
        }
    }
    return count;
}

QByteArray colorfulLogo()
{
    QImage logo(300, 200, QImage::Format_ARGB32);
    for (int y = 0; y < logo.height(); ++y) {
        for (int x = 0; x < logo.width(); ++x)
            logo.setPixelColor(x, y, QColor(x * 255 / 300, y * 255 / 200, 120, x < 20 ? 0 : 255));
    }
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    logo.save(&buffer, "PNG");
    return png;
}

// Semua tulisan ada di dalam area cetak dan tidak ada yang saling menimpa.
void checkPlacement(const PaintRecorder::Drawing &recorder, int paper)
{
    const qreal left = (paper - ReceiptPainter::printableMm(paper)) / 2.0 * kDots;
    const qreal right = left + ReceiptPainter::printableMm(paper) * kDots;
    for (int i = 0; i < recorder.texts.size(); ++i) {
        const auto &a = recorder.texts[i];
        QVERIFY2(a.box.left() >= left - 1 && a.box.right() <= right + 1, qPrintable(a.text));
        for (int j = i + 1; j < recorder.texts.size(); ++j) {
            const auto &b = recorder.texts[j];
            QVERIFY2(!a.box.adjusted(1, 5, -1, -5).intersects(b.box.adjusted(1, 5, -1, -5)), qPrintable(a.text + u" menimpa "_s + b.text));
        }
    }
}

} // namespace

class TstReceipt : public QObject
{
    Q_OBJECT
private slots:
    void teksLengkap_data()
    {
        QTest::addColumn<int>("paper");
        QTest::newRow("58") << 58;
        QTest::newRow("80") << 80;
    }
    void teksLengkap()
    {
        QFETCH(int, paper);
        const auto recorder = record(sampleReceipt(), paper);
        const auto words = recorder.words();
        for (const auto &text :
             {u"Toko Berkah"_s, u"Jl. Melati No. 8"_s, u"Telp. 0812 0000 0000"_s, u"23/12/2026 14.07"_s, u"No. 0047"_s, u"Kasir: Rina"_s,
              u"Beras ramos"_s, u"3 kg \u00d7 15.000"_s, u"45.000"_s, u"Subtotal"_s, u"106.500"_s, u"Diskon"_s, u"\u22121.500"_s, u"Total"_s,
              u"Rp105.000"_s, u"Tunai"_s, u"150.000"_s, u"Kembalian"_s, u"Terima kasih sudah berbelanja"_s})
            QVERIFY2(words.contains(text), qPrintable(text));
        QVERIFY(!words.contains(u"Salinan"_s));
        QVERIFY(!words.join(u' ').contains(u"dibatalkan"_s));
        checkPlacement(recorder, paper);
    }

    void tanpaDiskon_danBukanTunai()
    {
        auto receipt = sampleReceipt();
        receipt.discount = 0;
        receipt.total = receipt.subtotal;
        receipt.method = PayMethod::Qris;
        receipt.tendered = receipt.change = 0;
        const auto words = record(receipt, 58).words();
        QVERIFY(words.contains(u"QRIS"_s));
        for (const auto &text : {u"Subtotal"_s, u"Diskon"_s, u"Kembalian"_s, u"Tunai"_s})
            QVERIFY2(!words.contains(text), qPrintable(text));
    }

    void kasbon_data()
    {
        QTest::addColumn<int>("paper");
        QTest::newRow("58 mm") << 58;
        QTest::newRow("80 mm") << 80;
    }

    void kasbon()
    {
        QFETCH(int, paper);
        auto r = sampleReceipt();
        r.method = PayMethod::Debt;
        r.customer = u"Bu Ani"_s;
        r.tendered = 45'000;
        r.change = 0;
        r.debt = 60'000;
        auto lines = ReceiptPainter(r, paper).lines();
        QCOMPARE(lines.value(lines.indexOf(u"Dibayar"_s) + 1), u"45.000"_s);
        QCOMPARE(lines.value(lines.indexOf(u"Kasbon Bu Ani"_s) + 1), u"60.000"_s);
        QVERIFY(!lines.contains(u"Kembalian"_s) && !lines.contains(u"Tunai"_s));

        r.tendered = 0; // tanpa uang muka
        r.customer = u"Bapak Haji Muhammad Syarifuddin Gang Melati"_s;
        const ReceiptPainter painter(r, paper);
        lines = painter.lines();
        QVERIFY(!lines.contains(u"Dibayar"_s));
        QVERIFY(lines.join(u' ').contains(u"Gang Melati"_s)); // dibungkus, tidak dipotong
        QCOMPARE(lines.last() == u"Terima kasih sudah berbelanja"_s || lines.contains(u"60.000"_s), true);
        for (const auto &drawn : record(r, paper).texts)
            QVERIFY2(drawn.box.left() >= 0 && drawn.box.right() <= paper * kDots + 1, qPrintable(drawn.text));
    }

    void retur()
    {
        QFETCH(int, paper);
        auto r = sampleReceipt();
        r.returns = {{r.at.addSecs(3600), u"Rina"_s, u"Bu Siti"_s, ReturnReason::WrongItem, {}, 3400, {{u"Mi goreng instan"_s, u"pcs"_s, 1000, 0, 3400}}},
                     {r.at.addDays(1), u"Rina"_s, u"Bu Siti"_s, ReturnReason::Damaged, {}, 14'800, {{u"Beras ramos"_s, u"kg"_s, 1000, 0, 14'800}}}};
        const auto text = ReceiptPainter(r, paper).lines().join(u' ');
        QVERIFY(text.contains(u"Retur 1 pcs Mi goreng instan"_s));
        QVERIFY(text.contains(formatRupiah(-3400)));
        QVERIFY(text.contains(u"(24/12/2026)"_s));
        QCOMPARE(text.count(u"24/12/2026"_s), 1);
        const auto lines = ReceiptPainter(r, paper).lines();
        QCOMPARE(lines.value(lines.indexOf(u"Total setelah retur"_s) + 1), u"Rp86.800"_s);
        QVERIFY(lines.indexOf(u"Total setelah retur"_s) > lines.indexOf(u"Kembalian"_s));
        for (const auto &drawn : record(r, paper).texts)
            QVERIFY2(drawn.box.left() >= 0 && drawn.box.right() <= paper * kDots + 1, qPrintable(drawn.text));
    }

    void retur_data() { kasbon_data(); }

    void infoTokoKosong_tidakMeninggalkanBaris()
    {
        auto receipt = sampleReceipt();
        const auto full = ReceiptPainter(receipt, 58).sizeMm().height();
        receipt.shop.address.clear();
        receipt.shop.phone.clear();
        receipt.shop.footer.clear();
        const auto words = record(receipt, 58).words();
        QVERIFY(!words.join(u' ').contains(u"Telp."_s));
        QVERIFY(!words.contains(QString()));
        QVERIFY(ReceiptPainter(receipt, 58).sizeMm().height() < full - 10);
    }

    void ukuran_duaLebar()
    {
        const auto narrow = ReceiptPainter(sampleReceipt(), 58).sizeMm();
        const auto wide = ReceiptPainter(sampleReceipt(), 80).sizeMm();
        QCOMPARE(narrow.width(), 58);
        QCOMPARE(wide.width(), 80);
        QVERIFY(wide.height() < narrow.height());
        QCOMPARE(ReceiptPainter::printableMm(58), 48);
        QCOMPARE(ReceiptPainter::printableMm(80), 72);
    }

    void hanyaHitamPutih()
    {
        auto receipt = sampleReceipt();
        receipt.logo = colorfulLogo();
        receipt.voidedAt = receipt.at.addSecs(600);
        for (const int paper : {58, 80}) {
            const auto image = render(receipt, paper, false);
            QCOMPARE(grayPixels(image), 0);
        }
        QVERIFY(grayPixels(render(receipt, 58, true)) > 100); // pratinjau di layar tetap halus
    }

    void logo_diTengahDanMuat()
    {
        auto receipt = sampleReceipt();
        const auto without = ReceiptPainter(receipt, 58).sizeMm().height();
        receipt.logo = colorfulLogo();
        const auto recorder = record(receipt, 58);
        QCOMPARE(recorder.images.size(), 1);
        const auto box = recorder.images[0];
        QVERIFY(box.left() >= 5 * kDots && box.right() <= 53 * kDots);
        QVERIFY(qAbs(box.center().x() - 29 * kDots) <= 1);
        QVERIFY(ReceiptPainter(receipt, 58).sizeMm().height() > without + 5);
        receipt.logo = "bukan gambar"_ba;
        QCOMPARE(ReceiptPainter(receipt, 58).sizeMm().height(), without);
    }

    void logo_warnaPolosJadiHitamPekat()
    {
        // Kotak hijau bergaris hitam di tengah gambar yang pinggirnya kosong, bentuk logo yang paling umum.
        QImage picture(400, 400, QImage::Format_ARGB32);
        picture.fill(Qt::transparent);
        QPainter p(&picture);
        p.fillRect(100, 150, 200, 100, Qt::black);
        p.fillRect(102, 152, 196, 96, QColor(30, 97, 72));
        p.end();
        auto receipt = sampleReceipt();
        receipt.shop = {};
        const auto empty = ReceiptPainter(receipt, 58).sizeMm().height();
        QBuffer buffer(&receipt.logo);
        buffer.open(QIODevice::WriteOnly);
        picture.save(&buffer, "PNG");
        buffer.close();

        const auto box = record(receipt, 58).images.value(0);
        QVERIFY(qAbs(box.width() / box.height() - 2) < 0.1); // pinggir kosongnya tidak ikut memakan kertas
        const auto image = render(receipt, 58, false).copy(box.toAlignedRect().adjusted(2, 2, -2, -2));
        int white = 0;
        for (int y = 0; y < image.height(); ++y) {
            for (int x = 0; x < image.width(); ++x)
                white += (image.pixel(x, y) & 0xffffff) != 0;
        }
        QVERIFY2(white < image.width() * image.height() / 100, qPrintable(QString::number(white)));

        picture.fill(Qt::white); // tidak ada yang bisa dicetak
        receipt.logo.clear();
        buffer.open(QIODevice::WriteOnly);
        picture.save(&buffer, "PNG");
        buffer.close();
        QCOMPARE(ReceiptPainter(receipt, 58).sizeMm().height(), empty);
    }

    void namaPanjang_dibungkus()
    {
        auto receipt = sampleReceipt();
        const auto odd = u"Mbak's & Co 100% <b>kopi</b> \"spesial\" "_s.repeated(3).left(120).trimmed();
        receipt.lines[0].name = odd;
        receipt.lines[1].name = u"A"_s.repeated(90); // tanpa spasi sama sekali
        receipt.shop.name = u"Toko Kelontong Berkah Rezeki Melimpah Ruah Selamanya"_s;
        receipt.cashier = u"Siti Nurhaliza Kusumawardhani Binti Abdullah"_s;
        for (const int paper : {58, 80}) {
            const auto recorder = record(receipt, paper);
            checkPlacement(recorder, paper);
            const auto all = recorder.words().join(QString()).remove(u' ');
            QVERIFY(all.contains(QString(odd).remove(u' '))); // tidak ada huruf yang hilang
            QVERIFY(all.contains(u"A"_s.repeated(90)));
        }
    }

    void angkaBesar_tidakMenimpa()
    {
        auto receipt = sampleReceipt();
        receipt.lines[0] = {u"Beras premium"_s, u"karung"_s, 999'999'000, 999'999'999, 999'998'999'000'001};
        receipt.subtotal = receipt.total = receipt.tendered = 999'998'999'000'001;
        receipt.change = 0;
        for (const int paper : {58, 80}) {
            const auto recorder = record(receipt, paper);
            checkPlacement(recorder, paper);
            QVERIFY(recorder.words().contains(u"999.998.999.000.001"_s));
        }
    }

    void tandaSalinanDanBatal()
    {
        auto receipt = sampleReceipt();
        receipt.copy = true;
        QVERIFY(record(receipt, 58).words().contains(u"Salinan"_s));
        receipt.voidedAt = QDateTime({2026, 12, 23}, {14, 26});
        QVERIFY(record(receipt, 58).words().contains(u"Transaksi dibatalkan 14.26"_s));
        receipt.voidedAt = QDateTime({2026, 12, 24}, {9, 10}); // hari lain: tanggalnya ikut
        QVERIFY(record(receipt, 80).words().join(u' ').contains(u"Transaksi dibatalkan 24/12/2026 09.10"_s));
    }

    void pdf_satuHalamanPas()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath(u"struk.pdf"_s);
        const auto saved = saveReceiptPdf(sampleReceipt(), 58, path);
        QVERIFY(saved.ok());
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto pdf = QString::fromLatin1(file.readAll());
        QCOMPARE(pdf.count(QRegularExpression(u"/Type /Page\\b(?!s)"_s)), 1);
        const auto box = QRegularExpression(u"/MediaBox \\[0 0 ([0-9.]+) ([0-9.]+)\\]"_s).match(pdf);
        QVERIFY(box.hasMatch());
        const auto size = ReceiptPainter(sampleReceipt(), 58).sizeMm() * 72 / 25.4;
        QVERIFY(qAbs(box.captured(1).toDouble() - size.width()) < 1);
        QVERIFY(qAbs(box.captured(2).toDouble() - size.height()) < 1);
    }

    void pdf_tidakBisaDitulis()
    {
        QTemporaryDir dir;
        const auto saved = saveReceiptPdf(sampleReceipt(), 58, dir.filePath(u"tidak/ada/struk.pdf"_s));
        QVERIFY(!saved.ok());
        QCOMPARE(saved.error().code, ErrorCode::SaveFailed);
    }
};

KS_UI_TEST_MAIN(TstReceipt)
#include "tst_receipt.moc"
