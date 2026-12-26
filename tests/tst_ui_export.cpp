#include "app/dialogs/exportas.h"
#include "app/export/exportbutton.h"
#include "app/export/exporter.h"
#include "app/export/tablepages.h"
#include "app/screens/reports.h"
#include "core/exportfile.h"
#include "core/reporttables.h"
#include "paintrecorder.h"
#include "till.h"

#include <QComboBox>
#include <QPainter>
#include <QSignalSpy>

#include <windows.h>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

const char *kFormats[] = {"export.pdf", "export.xlsx", "export.csv", "export.ods", "export.html"};

struct Office : Till
{
    explicit Office(Page page = Page::Reports) : Till(true), button(page == Page::Reports ? "report.export" : "items.export")
    {
        shop.sampleDay();
        window.go(page);
        auto *exporting = get<ExportButton>(button);
        exporting->setPathChooser([this](const QString &suggested, const QString &) {
            asked = suggested;
            return folder.isEmpty() ? QString() : folder + u'/' + suggested;
        });
        exporting->setCsvStyle({});
    }
    void start(int format, int table = -1)
    {
        whenDialog([=](Dialog *dialog) {
            if (table >= 0)
                find<QComboBox>(dialog, u"export.table"_s)->setCurrentIndex(table);
            clickOn(find<QPushButton>(dialog, QString::fromLatin1(kFormats[format])));
        });
        clickOn(get<Button>(button));
    }
    Exporter &exporter() { return shop.context->exporter(); }
    QByteArray saved() const
    {
        QFile file(folder + u'/' + asked);
        return file.open(QIODevice::ReadOnly) ? file.readAll() : QByteArray();
    }
    QString message()
    {
        (void)QTest::qWaitFor([this] { return !exporter().busy(); }, 5000);
        QCoreApplication::processEvents();
        return toastText(&window);
    }

    const char *button;
    QTemporaryDir dir;
    QString folder = dir.path();
    QString asked;
};

SheetTable longTable(int rows)
{
    SheetTable table{u"Daftar transaksi"_s, {u"Nama"_s, u"Uang"_s}, {}};
    for (int i = 0; i < rows; ++i)
        table.rows << QList<Cell>{Cell::of(u"baris-%1"_s.arg(i)), Cell::money(i * 1000)};
    return table;
}

PaintRecorder::Drawing drawn(const TablePages &pages, int page)
{
    PaintRecorder recorder;
    QPainter painter(&recorder);
    pages.paint(painter, page);
    painter.end();
    return recorder.drawing;
}

} // namespace

class TstUiExport : public QObject
{
    Q_OBJECT
private slots:
    void limaFormat_data()
    {
        QTest::addColumn<int>("format");
        QTest::addColumn<QByteArray>("start");
        QTest::addColumn<QString>("name");
        QTest::newRow("pdf") << 0 << QByteArray("%PDF-") << u"Laporan 2026-12-17 sampai 2026-12-23.pdf"_s;
        QTest::newRow("xlsx") << 1 << QByteArray("PK\x03\x04") << u"Laporan 2026-12-17 sampai 2026-12-23.xlsx"_s;
        QTest::newRow("csv") << 2 << QByteArray("\xEF\xBB\xBFTanggal;Jam") << u"Daftar transaksi 2026-12-17 sampai 2026-12-23.csv"_s;
        QTest::newRow("ods") << 3 << QByteArray("PK\x03\x04") << u"Laporan 2026-12-17 sampai 2026-12-23.ods"_s;
        QTest::newRow("html") << 4 << QByteArray("<!DOCTYPE html>") << u"Laporan 2026-12-17 sampai 2026-12-23.html"_s;
    }

    void limaFormat()
    {
        QFETCH(int, format);
        QFETCH(QByteArray, start);
        QFETCH(QString, name);
        Office office;
        office.start(format);
        const auto message = office.message();
        QCOMPARE(office.asked, name);
        QVERIFY2(message.contains(name), qPrintable(message));
        QVERIFY(office.saved().startsWith(start));
        QVERIFY(office.saved().size() > 200);
    }

    void namaFile()
    {
        Office office;
        clickOn(office.get<Button>("report.today"));
        office.start(0);
        (void)office.message();
        QCOMPARE(office.asked, u"Laporan 2026-12-23.pdf"_s);
        Office items(Page::Items);
        items.start(2);
        (void)items.message();
        QCOMPARE(items.asked, u"Daftar barang 2026-12-23.csv"_s);
        QVERIFY(items.saved().contains("Mi goreng instan"));
    }

    void enter_memilihYangPertama()
    {
        Office office;
        whenDialog([](Dialog *) { QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return); });
        clickOn(office.get<Button>("report.export"));
        (void)office.message();
        QVERIFY(office.saved().startsWith("%PDF-"));
    }

    void tidakJadi()
    {
        Office office;
        office.folder.clear();
        office.start(1);
        QVERIFY(!office.exporter().busy());
        QCOMPARE(toastText(&office.window), QString());
        whenDialog([](Dialog *dialog) { dialog->reject(); });
        clickOn(office.get<Button>("report.export"));
        QVERIFY(!office.exporter().busy());
    }

    void csv_pilihTabel()
    {
        Office office;
        office.start(2, 0);
        (void)office.message();
        QCOMPARE(office.asked, u"Ringkasan 2026-12-17 sampai 2026-12-23.csv"_s);
        QVERIFY(office.saved().contains("Omzet;562000"));
    }

    void csv_menurutWindows()
    {
        Office office;
        office.get<ExportButton>("report.export")->setCsvStyle({u',', u'.'});
        office.start(2, 3);
        (void)office.message();
        QVERIFY(office.saved().contains("Beras ramos,17,kg,254528"));
        const auto style = windowsCsvStyle();
        QVERIFY(style.separator != style.decimal);
    }

    void sedangDibukaProgramLain()
    {
        Office office;
        const auto path = office.folder + u"/Laporan 2026-12-17 sampai 2026-12-23.xlsx"_s;
        QFile old(path);
        QVERIFY(old.open(QIODevice::WriteOnly) && old.write("lama") == 4);
        old.close();
        const auto handle = CreateFileW(reinterpret_cast<const wchar_t *>(path.utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(handle != INVALID_HANDLE_VALUE);
        office.start(1);
        const auto message = office.message();
        CloseHandle(handle);
        QCOMPARE(message, u"Laporan 2026-12-17 sampai 2026-12-23.xlsx sedang dibuka program lain. Tutup dulu, lalu coba lagi."_s);
        QCOMPARE(office.saved(), QByteArray("lama"));
        QCOMPARE(QDir(office.folder).entryList(QDir::Files).size(), 1);
        office.start(1);
        QVERIFY(office.message().contains(u"tersimpan"_s));
        QVERIFY(office.saved().startsWith("PK"));
    }

    void folderHilang()
    {
        Office office;
        office.folder += u"/tidak-ada"_s;
        office.start(4);
        QVERIFY(office.message().contains(u"tidak bisa disimpan"_s));
        QVERIFY(!QFileInfo::exists(office.folder));
        QVERIFY(office.get<Button>("report.export")->isEnabled());
    }

    void tidakMenahanLayar()
    {
        Office office;
        std::atomic_bool finish = false;
        office.exporter().setWriter([&finish](const ExportJob &) {
            while (!finish)
                QThread::msleep(5);
            return std::optional<Error>();
        });
        office.start(1);
        auto *button = office.get<Button>("report.export");
        QCOMPARE(button->label(), u"Menyimpan…"_s);
        QVERIFY(!button->isEnabled());
        office.window.go(Page::Items);
        QVERIFY(!office.get<Button>("items.export")->isEnabled());
        finish = true;
        QVERIFY(office.message().contains(u"tersimpan"_s));
        QCOMPARE(button->label(), u"Ekspor"_s);
        QVERIFY(office.get<Button>("items.export")->isEnabled());
    }

    void ditutupSelagiMenyimpan_ditunggu()
    {
        Office office;
        std::atomic_bool written = false;
        office.exporter().setWriter([&written](const ExportJob &) {
            QThread::msleep(300);
            written = true;
            return std::optional<Error>();
        });
        office.start(1);
        office.window.close();
        QVERIFY(written);
        QVERIFY(!office.window.isVisible());
    }

    void pdf_isinyaLengkap()
    {
        const TablePages pages(u"Laporan"_s, {longTable(100)}, u"id"_s);
        QVERIFY(pages.count() >= 2);
        QStringList all;
        for (int page = 0; page < pages.count(); ++page) {
            const auto drawing = drawn(pages, page);
            QStringList texts;
            for (const auto &text : drawing.texts) {
                texts << text.text;
                QVERIFY2(text.box.left() >= 0 && text.box.right() <= pages.size().width(), qPrintable(text.text));
                QVERIFY2(text.box.bottom() <= pages.size().height(), qPrintable(text.text));
            }
            QVERIFY(texts.contains(u"Nama"_s) && texts.contains(u"Uang"_s));
            QVERIFY(texts.contains(u"Halaman %1 dari %2"_s.arg(page + 1).arg(pages.count())));
            all << texts;
        }
        for (int i = 0; i < 100; ++i)
            QCOMPARE(all.count(u"baris-%1"_s.arg(i)), 1);
        QVERIFY(all.contains(u"99.000"_s));
    }

    void pdf_namaPanjangDibungkus()
    {
        SheetTable table{u"Barang"_s, {u"Nama"_s, u"Uang"_s}, {{Cell::of(u"Minuman serbuk rasa jeruk "_s.repeated(12).trimmed()), Cell::money(5000)}, {Cell::of(u"x"_s.repeated(300)), Cell::money(1)}}};
        const TablePages pages(u"Barang"_s, {table}, u"id"_s);
        const auto drawing = drawn(pages, 0);
        int lines = 0;
        for (const auto &text : drawing.texts) {
            lines += text.text.contains(u"serbuk"_s);
            QVERIFY(text.box.right() <= pages.size().width());
        }
        QVERIFY(lines >= 2);
    }

    void pdf_kataTidakPatah()
    {
        UiShop shop;
        shop.sampleDay();
        const TablePages pages(u"Laporan"_s, reportTables(shop.context->reports(), {{2026, 12, 23}, {2026, 12, 23}}, {}), u"id"_s);
        QStringList all;
        for (int page = 0; page < pages.count(); ++page)
            all << drawn(pages, page).words();
        QCOMPARE(all.count(u"Penjualan"_s), 5);
        const auto items = itemTable(shop.context->catalog());
        const TablePages list(items.name, {items}, u"id"_s);
        const auto words = drawn(list, 0).words();
        QVERIFY(words.contains(u"18990000001490"_s) && words.contains(u"8990000002400"_s));
        QCOMPARE(words.count(u"Daftar barang"_s), 1);
    }

    // nama panjang dan struk dari hari lain membuat kolomnya sempit
    void pdf_angkaTidakPatah()
    {
        UiShop shop;
        shop.sampleDay();
        auto table = reportTables(shop.context->reports(), {{2026, 12, 23}, {2026, 12, 23}}, {})[4];
        QCOMPARE(table.headers.size(), 11);
        for (auto &row : table.rows) {
            row[2] = Cell::of(u"0001 (23/12/2026)"_s);
            row[4] = Cell::of(u"Pembersih lantai Superpell 800 ml"_s);
            row[6] = Cell::of(u"Bu Nurhasanah"_s);
            row[7] = Cell::of(u"Rahmawati"_s);
            for (const int column : {8, 9, 10})
                row[column] = Cell::money(-1'350'000);
        }
        const auto broken = [](const SheetTable &sheet) {
            const TablePages pages(u"Laporan"_s, {sheet}, u"id"_s);
            QStringList words, missing;
            for (int page = 0; page < pages.count(); ++page)
                words << drawn(pages, page).words();
            for (const auto &row : sheet.rows) {
                for (const auto &cell : row) {
                    if (const auto text = cellText(cell, u"id"_s); cell.kind != Cell::Kind::Text && !text.isEmpty() && !words.contains(text))
                        missing << text;
                }
            }
            return missing;
        };
        QCOMPARE(broken(table), QStringList());
        table.rows[0][4] = table.rows[1][6] = table.rows[2][7] = Cell::of(u"Superpanjangsekalitanpaspasi"_s.repeated(3));
        QCOMPARE(broken(table), QStringList());
    }

    void pdf_banyakKolom_kertasTidur()
    {
        UiShop shop;
        const auto items = itemTable(shop.context->catalog());
        const TablePages pages(items.name, {items}, u"id"_s);
        QVERIFY(pages.size().width() > pages.size().height());
        QStringList all;
        for (int page = 0; page < pages.count(); ++page)
            all << drawn(pages, page).words();
        QVERIFY(all.contains(u"8990000001280"_s));
        QVERIFY(TablePages(u"Laporan"_s, reportTables(shop.context->reports(), {{2026, 12, 23}, {2026, 12, 23}}, {}), u"id"_s).size().height() > 8000);
    }

    void layarBarang_muat()
    {
        LanguageManager language;
        for (const auto &code : {u"id"_s, u"en"_s}) {
            Office office(Page::Items);
            language.set(code);
            office.window.resize(1280, 640);
            QTest::qWait(30);
            for (const char *name : {"items.categories", "items.export", "items.new"})
                QVERIFY2(seenWhole(office.get<Button>(name)) && !office.get<Button>(name)->isElided(), name);
        }
        language.set(u"id"_s);
    }

    void contohUntukDilihat()
    {
        const auto folder = qEnvironmentVariable("KASIRSTOK_EXPORT_DIR");
        if (folder.isEmpty())
            QSKIP("Hanya kalau diminta");
        Office office;
        const auto tables = reportTables(office.shop.context->reports(), {{2026, 12, 17}, {2026, 12, 23}}, {u"Toko Berkah"_s});
        QFile report(folder + u"/laporan.pdf"_s), items(folder + u"/barang.pdf"_s);
        QVERIFY(report.open(QIODevice::WriteOnly) && report.write(toPdf(u"Laporan 17 sampai 23 Desember 2026"_s, tables, u"id"_s)) > 0);
        const auto list = itemTable(office.shop.context->catalog());
        QVERIFY(items.open(QIODevice::WriteOnly) && items.write(toPdf(list.name, {list}, u"id"_s)) > 0);
    }
};

KS_UI_TEST_MAIN(TstUiExport)
#include "tst_ui_export.moc"
