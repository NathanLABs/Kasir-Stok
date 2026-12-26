#include "app/ui/table.h"
#include "uisupport.h"

#include <QHeaderView>
#include <QSignalSpy>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

QList<TableRow> rows(const QList<qint64> &ids)
{
    QList<TableRow> list;
    for (const auto id : ids)
        list << TableRow{id, {{u"baris %1"_s.arg(id)}, {QString::number(id * 1000), TableCell::Look::Strong}}};
    return list;
}

struct Sheet
{
    explicit Sheet(const QList<qint64> &ids)
    {
        table.setColumns({{u"Nama"_s}, {u"Total"_s, 120, Qt::AlignRight}});
        table.setRows(rows(ids));
        table.resize(500, 300);
        table.show();
        if (!QTest::qWaitForWindowActive(&table))
            qFatal("Jendela tidak aktif");
    }
    void click(int row)
    {
        const auto rect = table.visualRect(table.model()->index(row, 0));
        QTest::mouseClick(table.viewport(), Qt::LeftButton, {}, rect.center());
    }
    DataTable table;
};

} // namespace

class TstTable : public QObject
{
    Q_OBJECT
private slots:
    void isiDanKolom()
    {
        Sheet s({7, 8, 9});
        QCOMPARE(s.table.rowCount(), 3);
        QCOMPARE(s.table.idAt(1), 8);
        QCOMPARE(s.table.textAt(1, 0), u"baris 8"_s);
        QCOMPARE(s.table.textAt(1, 1), u"8000"_s);
        QCOMPARE(s.table.model()->headerData(1, Qt::Horizontal).toString(), u"Total"_s);
        QCOMPARE(s.table.columnWidth(1), 120);
        QCOMPARE(s.table.columnWidth(0), s.table.viewport()->width() - 120);
    }

    void kolomTambahan_hilangKalauSempit()
    {
        DataTable table;
        table.setColumns({{u"Nama"_s}, {u"Modal"_s, 130, Qt::AlignRight, 600}, {u"Harga"_s, 100, Qt::AlignRight}});
        table.setRows({{1, {{u"Mi"_s}, {u"2.950"_s}, {u"3.500"_s}}}});
        table.resize(700, 300);
        table.show();
        QCoreApplication::processEvents();
        QVERIFY(!table.isColumnHidden(1));
        table.resize(500, 300);
        QCoreApplication::processEvents();
        QVERIFY(table.isColumnHidden(1));
        QCOMPARE(table.columnWidth(0), table.viewport()->width() - 100);
    }

    void teksPanjang_duaBaris()
    {
        DataTable table;
        table.setColumns({{u"Nama"_s, 100}, {u"Keterangan"_s, 0, Qt::AlignLeft, 0, true}});
        const auto text = u"Siap: Rp3.500 per pcs, modal Rp2.950, stok 96, dus 40 pcs Rp128.000"_s;
        table.setRows({{1, {{u"Mi"_s}, {text}}}, {2, {{u"Teh"_s}, {u"Siap"_s}}}});
        table.resize(400, 300);
        table.show();
        QVERIFY(QTest::qWaitForWindowActive(&table));
        QVERIFY(table.rowHeight(0) > table.rowHeight(1));
        QCOMPARE(table.rowHeight(1), 46);
        table.resize(900, 300);
        QTRY_COMPARE(table.rowHeight(0), 46);
        table.resize(400, 300);
        QTRY_VERIFY(table.rowHeight(0) > 46);
        table.setRows({{2, {{u"Teh"_s}, {u"Siap"_s}}}, {1, {{u"Mi"_s}, {text}}}});
        QCOMPARE(table.rowHeight(0), 46);
        QVERIFY(table.rowHeight(1) > 46);
    }

    void klikDanPanah_memberiTahu()
    {
        Sheet s({7, 8, 9});
        QSignalSpy picked(&s.table, &DataTable::picked);
        s.click(1);
        QCOMPARE(picked.size(), 1);
        QCOMPARE(picked[0][0].toLongLong(), 8);
        QTest::keyClick(&s.table, Qt::Key_Down);
        QCOMPARE(picked.size(), 2);
        QCOMPARE(s.table.selected(), 9);
        QTest::keyClick(&s.table, Qt::Key_Down);
        QCOMPARE(picked.size(), 2);
    }

    void klikDitolak_sorotannyaKembali()
    {
        Sheet s({1, 2, 3});
        s.table.select(1);
        QList<qint64> asked;
        connect(&s.table, &DataTable::picked, &s.table, [&](qint64 id) {
            asked << id;
            s.table.select(1);
        });
        s.click(2);
        QCOMPARE(asked, QList<qint64>{3});
        QCOMPARE(s.table.selected(), std::optional<qint64>(1));
        const auto lit = s.table.selectionModel()->selectedRows();
        QCOMPARE(lit.size(), 1);
        QCOMPARE(s.table.idAt(lit.first().row()), 1);
    }

    void panahDitolak_sorotannyaKembali()
    {
        Sheet s({1, 2, 3});
        s.table.select(1);
        s.table.setFocus();
        connect(&s.table, &DataTable::picked, &s.table, [&] { s.table.select(1); });
        QTest::keyClick(&s.table, Qt::Key_Down);
        QCOMPARE(s.table.selected(), std::optional<qint64>(1));
        const auto lit = s.table.selectionModel()->selectedRows();
        QCOMPARE(lit.size(), 1);
        QCOMPARE(s.table.idAt(lit.first().row()), 1);
    }

    void dicapaiDenganTab_belumMemilih()
    {
        Sheet s({7, 8, 9});
        QSignalSpy picked(&s.table, &DataTable::picked);
        s.table.clearFocus();
        s.table.setFocus(Qt::TabFocusReason);
        QVERIFY(s.table.hasFocus());
        QCOMPARE(picked.size(), 0);
        QVERIFY(!s.table.selected());
        QTest::keyClick(&s.table, Qt::Key_Down);
        QCOMPARE(picked.size(), 1);
        QCOMPARE(s.table.selected(), std::optional<qint64>(7));
    }

    void daftarPilihan_panahLaluEnter()
    {
        Sheet s({7, 8, 9});
        s.table.setChooser(true);
        QSignalSpy picked(&s.table, &DataTable::picked);
        s.table.setFocus(Qt::TabFocusReason);
        QTest::keyClick(&s.table, Qt::Key_Down);
        QTest::keyClick(&s.table, Qt::Key_Down);
        QCOMPARE(picked.size(), 0);
        QTest::keyClick(&s.table, Qt::Key_Return);
        QCOMPARE(picked.size(), 1);
        QCOMPARE(picked[0][0].toLongLong(), 8);
        s.click(1);
        s.click(2);
        QCOMPARE(picked.size(), 3);
        QCOMPARE(picked[1][0].toLongLong(), 8);
        QCOMPARE(picked[2][0].toLongLong(), 9);
    }

    void isiBaru_pilihannyaTetap()
    {
        Sheet s({7, 8, 9});
        s.table.select(8);
        QSignalSpy picked(&s.table, &DataTable::picked);
        s.table.setRows(rows({10, 7, 8, 9}));
        QCOMPARE(s.table.selected(), 8);
        QVERIFY(picked.isEmpty());
        s.table.setRows(rows({10, 7}));
        QVERIFY(!s.table.selected());
        s.table.select(7);
        QCOMPARE(s.table.selected(), 7);
        s.table.select(999);
        QVERIFY(!s.table.selected());
    }

    void barisTerpilih_sudutnyaBersih()
    {
        Sheet s({7, 8, 9});
        s.table.select(8);
        QImage image(s.table.viewport()->size(), QImage::Format_RGB32);
        image.fill(Qt::white);
        s.table.viewport()->render(&image, {}, {}, QWidget::DrawChildren);
        const auto row = s.table.visualRect(s.table.model()->index(1, 0));
        const auto at = [&](int x, int y) { return image.pixelColor(x, y); };
        QCOMPARE(at(row.center().x(), row.top() + 4), theme::color(theme::Token::Selected));
        for (const int y : {row.top() + 1, row.bottom()}) {
            QVERIFY2(at(0, y).lightness() > 200, qPrintable(at(0, y).name()));
            QVERIFY2(at(s.table.viewport()->width() - 1, y).lightness() > 200, qPrintable(at(s.table.viewport()->width() - 1, y).name()));
        }
    }

    void panelKosong_bergantian()
    {
        TablePanel panel;
        panel.table()->setColumns({{u"Nama"_s}});
        panel.show();
        panel.setRows({}, u"Belum ada isinya"_s, u"Tambah dulu."_s);
        QVERIFY(visibleTexts(&panel).contains(u"Belum ada isinya"_s));
        QVERIFY(!panel.table()->isVisible());
        panel.setRows({{1, {{u"satu"_s}}}}, u"Belum ada isinya"_s, u"Tambah dulu."_s);
        QVERIFY(panel.table()->isVisible());
        QVERIFY(!visibleTexts(&panel).contains(u"Belum ada isinya"_s));
    }

    void sepuluhRibuTeksPanjang_tetapCepat()
    {
        QList<TableRow> many;
        for (int i = 0; i < 10'000; ++i)
            many << TableRow{i, {{u"Barang %1"_s.arg(i)}, {u"Siap: Rp%1 per pcs, modal Rp2.950, stok 96, dus 40 pcs Rp128.000, renteng 5 pcs Rp17.000"_s.arg(i)}}};
        DataTable table;
        table.setColumns({{u"Nama"_s, 210}, {u"Keterangan"_s, 0, Qt::AlignLeft, 0, true}});
        table.resize(800, 300);
        table.show();
        QVERIFY(QTest::qWaitForWindowActive(&table));
        QElapsedTimer timer;
        timer.start();
        table.setRows(many);
        const auto first = timer.restart();
        table.setRows(many);
        qInfo() << "isi" << first << "ms, isi lagi" << timer.elapsed() << "ms";
        QVERIFY(table.rowHeight(9'999) > 46);
        QVERIFY(first < 1500 && timer.elapsed() < 1500);
    }

    void sepuluhRibuBaris_tetapCepat()
    {
        QList<qint64> ids(10'000);
        std::iota(ids.begin(), ids.end(), 1);
        Sheet s(ids);
        QElapsedTimer timer;
        timer.start();
        s.table.setRows(rows(ids));
        s.table.select(9'999);
        s.table.grab();
        QVERIFY2(timer.elapsed() < 500, qPrintable(QString::number(timer.elapsed())));
        QVERIFY(s.table.viewport()->rect().intersects(s.table.visualRect(s.table.model()->index(9'998, 0))));
    }
};

KS_UI_TEST_MAIN(TstTable)
#include "tst_table.moc"
