#include "app/dialogs/importitems.h"
#include "app/images.h"
#include "app/screens/items.h"
#include "app/ui/table.h"
#include "app/ui/theme.h"
#include "core/exportfile.h"
#include "core/importfile.h"
#include "core/reporttables.h"
#include "core/zipfile.h"
#include "till.h"

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

struct Office : Till
{
    explicit Office(bool owner = true) : Till(owner)
    {
        window.go(Page::Items);
        if (auto *items = window.findChild<ItemsScreen *>())
            items->setImportHooks({[this] { return file; }, [this](const QString &folder) { opened = folder; }});
    }
    void write(const QByteArray &content, const QString &name = u"barang.csv"_s)
    {
        file = dir.filePath(name);
        QFile out(file);
        QVERIFY(out.open(QIODevice::WriteOnly) && out.write(content) == content.size());
    }
    void import(const std::function<void(Dialog *)> &action)
    {
        whenDialog([&](Dialog *dialog) {
            if (!file.isEmpty())
                clickOn(find<Button>(dialog, u"import.file"_s));
            action(dialog);
        });
        clickOn(get<Button>("items.import"));
    }
    CatalogService &catalog() { return shop.context->catalog(); }
    qsizetype itemCount() { return catalog().list(ItemFilter::All, {}).size(); }
    QStringList safetyCopies() const { return QDir(shop.context->backup().folder()).entryList({u"sebelum-impor_*.db"_s}, QDir::Files); }

    QTemporaryDir dir;
    QString file, opened;
};

QString summary(Dialog *dialog)
{
    return find<QLabel>(dialog, u"import.summary"_s)->text();
}

QByteArray mixedFile()
{
    QByteArray csv = "Nama;Harga jual;Barcode;Stok awal;Harga modal\n";
    for (int i = 1; i <= 10; ++i)
        csv += "Barang " + QByteArray::number(i) + ";" + QByteArray::number(1000 * i) + ";;5;900\n";
    csv += "Mi goreng instan;3600;;;\nTeh botol dingin;4500;8990000001350;;\n";
    csv += "Rusak 1;;;;\nRusak 2;3,5;;;\nRusak 3;1000;8,99E+12;;\n";
    return csv;
}

} // namespace

class TstUiImport : public QObject
{
    Q_OBJECT
private slots:
    void contoh_siapSemua_data()
    {
        QTest::addColumn<QString>("name");
        QTest::newRow("xlsx") << u"contoh-barang.xlsx"_s;
        QTest::newRow("csv") << u"contoh-barang.csv"_s;
    }

    void contoh_siapSemua()
    {
        QFETCH(QString, name);
        UiShop shop(UiShop::Fill::People);
        QFile file(QStringLiteral(KS_SOURCE_DIR) + u"/Preparation/"_s + name);
        QVERIFY2(file.open(QIODevice::ReadOnly), qPrintable(file.fileName()));
        const auto rows = readSheet(file.readAll(), name);
        QVERIFY(rows.ok());
        const auto plan = shop.context->importer().plan(rows.value()).value();
        QCOMPARE(plan.count(ImportRow::Status::New), 12);
        QCOMPARE(plan.rows.size(), 12);
        QVERIFY(shop.context->importer().save(plan, ExistingItems::Skip, {shop.owner().id}).ok());
        QStringList lines;
        for (const auto &row : itemTable(shop.context->catalog()).rows) {
            QStringList cells;
            for (const auto &cell : row)
                cells << cellText(cell, u"id"_s);
            lines << cells.join(u'|');
        }
        static QStringList first;
        if (first.isEmpty())
            first = lines;
        QCOMPARE(lines, first);
        QVERIFY(lines.join(u'\n').contains(u"Timbangan"_s) && lines.join(u'\n').contains(u"Takaran"_s) && lines.join(u'\n').contains(u"dus"_s));
    }

    void ringkasan()
    {
        Office office;
        office.write(mixedFile());
        office.import([&](Dialog *dialog) {
            QCOMPARE(summary(dialog), u"10 siap, 2 sudah ada, 3 bermasalah"_s);
            auto *table = find<DataTable>(dialog, u"import.table"_s);
            QCOMPARE(table->rowCount(), 15);
            QCOMPARE(table->textAt(0, 0), u"14"_s);
            QCOMPARE(table->textAt(0, 1), u"Rusak 1"_s);
            QCOMPARE(table->textAt(0, 2), u"Harga jualnya belum diisi."_s);
            QVERIFY(table->textAt(1, 2).contains(u"3,5"_s));
            QVERIFY(table->textAt(2, 2).contains(u"8,99E+12"_s));
            QCOMPARE(table->textAt(3, 1), u"Barang 1"_s);
            QCOMPARE(table->textAt(3, 2), u"Siap: Rp1.000 per pcs, modal Rp900, stok 5"_s);
            QCOMPARE(table->textAt(13, 1), u"Mi goreng instan"_s);
            QCOMPARE(table->textAt(13, 2), u"Sudah ada"_s);
            QVERIFY(!find<QLabel>(dialog, u"import.notice"_s)->isVisible());
            QCOMPARE(find<Button>(dialog, u"import.save"_s)->label(), u"Simpan 10 barang"_s);
            dialog->reject();
        });
        QCOMPARE(office.itemCount(), 24);
        QVERIFY(office.safetyCopies().isEmpty());
    }

    void simpan()
    {
        Office office;
        office.write(mixedFile());
        office.import([&](Dialog *dialog) { clickOn(find<Button>(dialog, u"import.save"_s)); });
        QCOMPARE(toastText(&office.window), u"10 barang tersimpan."_s);
        QCOMPARE(office.itemCount(), 34);
        QCOMPARE(office.catalog().search(u"Barang 10"_s, {}).value(0).stockQty, 5000);
        QCOMPARE(office.catalog().item(office.shop.id("mi"))->base().price, 3500);
        QCOMPARE(office.get<DataTable>("items.table")->rowCount(), 34);
        QCOMPARE(office.safetyCopies().size(), 1);
        const auto copy = office.shop.context->backup().inspect(QDir(office.shop.context->backup().folder()).filePath(office.safetyCopies().first()));
        QVERIFY(copy.ok());
        QCOMPARE(copy.value().itemCount, 24);
    }

    void sudahAda_perbaruiHarga()
    {
        Office office;
        office.write(mixedFile());
        office.import([&](Dialog *dialog) {
            auto *existing = find<Segmented>(dialog, u"import.existing"_s);
            QCOMPARE(existing->current(), 0);
            clickOn(existing->button(1));
            auto *table = find<DataTable>(dialog, u"import.table"_s);
            QCOMPARE(table->textAt(3, 2), u"Sudah ada: Rp3.500 jadi Rp3.600"_s);
            QCOMPARE(table->textAt(4, 2), u"Sudah ada: Rp4.000 jadi Rp4.500"_s);
            QCOMPARE(summary(dialog), u"10 siap, 2 sudah ada, 2 harga berubah, 3 bermasalah"_s);
            QCOMPARE(find<Button>(dialog, u"import.save"_s)->label(), u"Simpan 10 barang, perbarui 2 harga"_s);
            clickOn(find<Button>(dialog, u"import.save"_s));
        });
        QCOMPARE(toastText(&office.window), u"10 barang tersimpan, 2 harga diperbarui."_s);
        QCOMPARE(office.catalog().item(office.shop.id("mi"))->base().price, 3600);
        QCOMPARE(office.catalog().item(office.shop.id("teh"))->base().price, 4500);
        QCOMPARE(office.catalog().item(office.shop.id("teh"))->name, u"Teh botol 350 ml"_s);
    }

    // 3 harga diganti di antara 24 barang
    void hargaBerubah_palingAtas()
    {
        Office office;
        auto table = itemTable(office.catalog());
        const auto price = table.headers.indexOf(u"Harga jual"_s);
        for (const int row : {7, 15, 23})
            table.rows[row][price] = Cell::money(table.rows[row][price].number + 500);
        office.write(toCsv(table, CsvStyle{}));
        office.import([&](Dialog *dialog) {
            clickOn(find<Segmented>(dialog, u"import.existing"_s)->button(1));
            auto *list = find<DataTable>(dialog, u"import.table"_s);
            QCOMPARE(summary(dialog), u"24 sudah ada, 3 harga berubah"_s);
            for (int row = 0; row < 24; ++row)
                QCOMPARE(list->textAt(row, 2) == u"Sudah ada: harganya tetap"_s, row >= 3);
            QCOMPARE(find<Button>(dialog, u"import.save"_s)->label(), u"Perbarui 3 harga"_s);
            clickOn(find<Button>(dialog, u"import.save"_s));
        });
        QCOMPARE(toastText(&office.window), u"3 harga diperbarui."_s);
    }

    void hargaSamaSemua_tidakAdaYangDisimpan()
    {
        Office office;
        office.write("Nama;Harga jual\nMi goreng instan;3500\n");
        office.import([&](Dialog *dialog) {
            clickOn(find<Segmented>(dialog, u"import.existing"_s)->button(1));
            QCOMPARE(summary(dialog), u"1 sudah ada, harganya sama semua"_s);
            QVERIFY(!find<Button>(dialog, u"import.save"_s)->isEnabled());
            dialog->reject();
        });
    }

    void hargaKecil_diAtas()
    {
        Office office;
        office.write("Nama;Harga jual;Satuan\nBeras 1 kg;15000;\nBeras 25 kg;340;\nVanili;25;gram\n");
        office.import([&](Dialog *dialog) {
            auto *table = find<DataTable>(dialog, u"import.table"_s);
            QCOMPARE(summary(dialog), u"3 siap, 1 di bawah Rp1.000"_s);
            QCOMPARE(table->textAt(0, 1), u"Beras 25 kg"_s);
            dialog->reject();
        });
    }

    void ribuanHilang_diberitahu()
    {
        Office office;
        office.write("Nama;Harga jual;Harga modal\nBeras 1 kg;15;13\nMinyak;22;20\nGula;18000;17\n");
        office.import([&](Dialog *dialog) {
            QCOMPARE(find<QLabel>(dialog, u"import.notice"_s)->text(), u"Banyak harga di file ini kehilangan ribuannya, misalnya 15.000 jadi 15. Betulkan juga kolom modal, kemasan, dan stoknya."_s);
            QCOMPARE(summary(dialog), u"3 bermasalah"_s);
            dialog->reject();
        });
    }

    // harga dus ada di ujung kalimatnya
    void keteranganPanjang_tidakTerpotong()
    {
        Office office;
        QFile example(QStringLiteral(KS_SOURCE_DIR) + u"/Preparation/contoh-barang.xlsx"_s);
        QVERIFY(example.open(QIODevice::ReadOnly));
        office.write(example.readAll(), u"contoh.xlsx"_s);
        office.import([&](Dialog *dialog) {
            auto *table = find<DataTable>(dialog, u"import.table"_s);
            int tall = 0;
            for (int row = 0; row < table->rowCount(); ++row) {
                const int room = table->columnWidth(2) - 20;
                const bool wide = QFontMetrics(theme::font(15, 400)).horizontalAdvance(table->textAt(row, 2)) > room;
                QCOMPARE(table->rowHeight(row) > 46, wide);
                tall += wide;
            }
            QCOMPARE(tall, 2);
            dialog->reject();
        });
    }

    void yangAkanDisimpan_kelihatan()
    {
        Office office;
        office.write("Nama;Harga jual;Harga modal;Stok awal;Satuan;Kemasan;Isi kemasan;Harga kemasan;Rak;Catatan\n"
                     "Kecap;11000;9000;24;botol;dus;12;125000;A1;\nMinyak;19800;22000;10;;;;;;\nGula;18000;;;kg;;;;;\n"
                     "Mi goreng instan;2500;;;pcs;dus;40;128000;;\nTeh botol 350 ml;4000;;;botol;;;;;\n");
        office.import([&](Dialog *dialog) {
            auto *table = find<DataTable>(dialog, u"import.table"_s);
            const auto note = [&](const QString &name) {
                for (int row = 0; row < table->rowCount(); ++row) {
                    if (table->textAt(row, 1) == name)
                        return table->textAt(row, 2);
                }
                return QString();
            };
            QCOMPARE(find<QLabel>(dialog, u"import.notice"_s)->text(), u"Kolom yang tidak dipakai: Rak, Catatan."_s);
            QCOMPARE(summary(dialog), u"3 siap, 2 sudah ada, 1 di bawah modal"_s);
            QCOMPARE(note(u"Kecap"_s), u"Siap: Rp11.000 per botol, modal Rp9.000, stok 24, dus 12 botol Rp125.000"_s);
            QCOMPARE(note(u"Minyak"_s), u"Siap: Rp19.800 per pcs, di bawah modal Rp22.000, stok 10"_s);
            QCOMPARE(note(u"Gula"_s), u"Siap: Rp18.000 per kg, ditimbang"_s);
            clickOn(find<Segmented>(dialog, u"import.existing"_s)->button(1));
            QCOMPARE(summary(dialog), u"3 siap, 2 sudah ada, 1 harga berubah, 2 di bawah modal"_s);
            QCOMPARE(note(u"Mi goreng instan"_s), u"Sudah ada: Rp3.500 jadi Rp2.500, di bawah modal Rp2.950"_s);
            QCOMPARE(note(u"Teh botol 350 ml"_s), u"Sudah ada: harganya tetap"_s);
            dialog->reject();
        });
    }

    void beberapaLembar_disebutkan()
    {
        const auto sheet = [](const QByteArray &price) {
            return "<worksheet><sheetData><row><c t=\"str\"><v>Nama</v></c><c t=\"str\"><v>Harga jual</v></c></row><row><c t=\"str\"><v>Kecap</v></c><c><v>" + price + "</v></c></row></sheetData></worksheet>";
        };
        const auto file = writeZip({{u"xl/workbook.xml"_s, "<workbook xmlns:r=\"http://schemas.openxmlformats.org/officeDocument/2006/relationships\"><bookViews><workbookView activeTab=\"1\"/></bookViews><sheets>"
                                                           "<sheet name=\"Januari\" sheetId=\"1\" r:id=\"rId1\"/><sheet name=\"Desember\" sheetId=\"2\" r:id=\"rId2\"/><sheet name=\"Lama\" sheetId=\"3\" r:id=\"rId1\"/></sheets></workbook>"},
                                    {u"xl/_rels/workbook.xml.rels"_s, "<Relationships><Relationship Id=\"rId1\" Target=\"worksheets/sheet1.xml\"/><Relationship Id=\"rId2\" Target=\"worksheets/sheet2.xml\"/></Relationships>"},
                                    {u"xl/worksheets/sheet1.xml"_s, sheet("9000")}, {u"xl/worksheets/sheet2.xml"_s, sheet("12000")}});
        Office office;
        office.write(file.value(), u"daftar.xlsx"_s);
        office.import([&](Dialog *dialog) {
            QCOMPARE(find<QLabel>(dialog, u"import.notice"_s)->text(), u"Yang dibaca lembar Desember. 2 lembar lain tidak ikut."_s);
            QCOMPARE(find<DataTable>(dialog, u"import.table"_s)->textAt(0, 2), u"Siap: Rp12.000 per pcs"_s);
            office.write("Nama;Barcode\nA;1\n", u"kedua.csv"_s);
            clickOn(find<Button>(dialog, u"import.file"_s));
            QVERIFY(!find<QLabel>(dialog, u"import.notice"_s)->isVisible());
            dialog->reject();
        });
    }

    void semuaSudahAda()
    {
        Office office;
        office.write("Nama;Harga jual\nMi goreng instan;3600\n");
        office.import([&](Dialog *dialog) {
            auto *save = find<Button>(dialog, u"import.save"_s);
            QVERIFY(!save->isEnabled());
            clickOn(find<Segmented>(dialog, u"import.existing"_s)->button(1));
            QVERIFY(save->isEnabled());
            QCOMPARE(save->label(), u"Perbarui 1 harga"_s);
            dialog->reject();
        });
    }

    void semuaBermasalah()
    {
        Office office;
        office.write("Nama;Harga jual\nA;\nB;x\n");
        office.import([&](Dialog *dialog) {
            QCOMPARE(summary(dialog), u"2 bermasalah"_s);
            QVERIFY(!find<Button>(dialog, u"import.save"_s)->isEnabled());
            QVERIFY(!find<Segmented>(dialog, u"import.existing"_s)->isVisible());
            QVERIFY(visibleTexts(dialog).join(u' ').contains(u"Betulkan"_s));
            QTest::keyClick(dialog, Qt::Key_Return);
            QVERIFY(dialog->isVisible());
            dialog->reject();
        });
    }

    void fileDitolak_laluDiganti()
    {
        Office office;
        office.write("Nama;Barcode\nA;1\n");
        office.import([&](Dialog *dialog) {
            QCOMPARE(dialog->error(), u"Kolom Harga jual tidak ada. Samakan judul kolomnya dengan file contoh."_s);
            QVERIFY(!find<Button>(dialog, u"import.save"_s)->isEnabled());
            office.write("Nama;Harga jual\nA;100\nB;200\n", u"kedua.csv"_s);
            clickOn(find<Button>(dialog, u"import.file"_s));
            QCOMPARE(dialog->error(), QString());
            QCOMPARE(summary(dialog), u"2 siap, 2 di bawah Rp1.000"_s);
            office.file.clear();
            clickOn(find<Button>(dialog, u"import.file"_s));
            QCOMPARE(summary(dialog), u"2 siap, 2 di bawah Rp1.000"_s);
            office.file = office.dir.filePath(u"tidak-ada.xlsx"_s);
            clickOn(find<Button>(dialog, u"import.file"_s));
            QVERIFY(!dialog->error().isEmpty());
            QVERIFY(!find<Button>(dialog, u"import.save"_s)->isEnabled());
            dialog->reject();
        });
    }

    void cadanganGagal()
    {
        Office office;
        const auto folder = office.shop.context->backup().folder();
        QDir(folder).removeRecursively();
        QFile blocker(folder);
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        office.write("Nama;Harga jual\nA;100\n");
        office.import([&](Dialog *dialog) {
            clickOn(find<Button>(dialog, u"import.save"_s));
            QVERIFY(dialog->isVisible());
            QVERIFY(dialog->error().contains(u"Cadangan"_s));
            QVERIFY(find<Button>(dialog, u"import.save"_s)->isEnabled());
            dialog->reject();
        });
        QCOMPARE(office.itemCount(), 24);
        QVERIFY(QFile::remove(folder));
    }

    void bukaFolderContoh()
    {
        Office office;
        office.import([&](Dialog *dialog) {
            clickOn(find<Button>(dialog, u"import.examples"_s));
            dialog->reject();
        });
        QCOMPARE(office.opened, preparationDir());
    }

    void banyakBarang_klikDuaKali()
    {
        Office office;
        QByteArray csv = "Nama;Harga jual;Stok awal;Harga modal\n";
        for (int i = 0; i < 1000; ++i)
            csv += "Barang " + QByteArray::number(i) + ";1500;10;1200\n";
        office.write(csv);
        office.import([&](Dialog *dialog) {
            auto *save = find<Button>(dialog, u"import.save"_s);
            QTest::mouseClick(save, Qt::LeftButton);
            QTest::mouseClick(save, Qt::LeftButton);
        });
        QCOMPARE(office.itemCount(), 1024);
        QCOMPARE(office.safetyCopies().size(), 1);
    }

    void kasir_tidakPunyaTombolnya()
    {
        Office office(false);
        QCOMPARE(office.window.current(), Page::Cashier);
        QVERIFY(!office.get<Button>("items.import")->isVisible());
    }

    void formulirBelumDisimpan_ditanyaDulu()
    {
        Office office;
        clickOn(office.get<Button>("items.new"));
        typeInto(office.get<QLineEdit>("form.name"), u"Setengah jadi"_s);
        whenDialog([](Dialog *dialog) { dialog->reject(); });
        clickOn(office.get<Button>("items.import"));
        QCOMPARE(office.get<QLineEdit>("form.name")->text(), u"Setengah jadi"_s);
    }
};

KS_UI_TEST_MAIN(TstUiImport)
#include "tst_ui_import.moc"
