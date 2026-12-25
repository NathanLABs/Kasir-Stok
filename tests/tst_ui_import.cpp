#include "app/dialogs/importitems.h"
#include "app/images.h"
#include "app/screens/items.h"
#include "app/ui/table.h"
#include "core/exportfile.h"
#include "core/importfile.h"
#include "core/reporttables.h"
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
            QCOMPARE(table->textAt(3, 1), u"Mi goreng instan"_s);
            QCOMPARE(table->textAt(3, 2), u"Sudah ada"_s);
            QCOMPARE(table->textAt(5, 2), u"Siap"_s);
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
            QCOMPARE(find<Button>(dialog, u"import.save"_s)->label(), u"Simpan 10 barang, perbarui 2 harga"_s);
            clickOn(find<Button>(dialog, u"import.save"_s));
        });
        QCOMPARE(toastText(&office.window), u"10 barang tersimpan, 2 harga diperbarui."_s);
        QCOMPARE(office.catalog().item(office.shop.id("mi"))->base().price, 3600);
        QCOMPARE(office.catalog().item(office.shop.id("teh"))->base().price, 4500);
        QCOMPARE(office.catalog().item(office.shop.id("teh"))->name, u"Teh botol 350 ml"_s);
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
            QCOMPARE(dialog->error(), u"Kolom Harga jual tidak ada. Pakai susunan seperti file contoh."_s);
            QVERIFY(!find<Button>(dialog, u"import.save"_s)->isEnabled());
            office.write("Nama;Harga jual\nA;100\nB;200\n", u"kedua.csv"_s);
            clickOn(find<Button>(dialog, u"import.file"_s));
            QCOMPARE(dialog->error(), QString());
            QCOMPARE(summary(dialog), u"2 siap"_s);
            office.file.clear();
            clickOn(find<Button>(dialog, u"import.file"_s));
            QCOMPARE(summary(dialog), u"2 siap"_s);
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
