#include "app/receipt/receiptpainter.h"
#include "app/receipt/receiptview.h"
#include "app/screens/history.h"
#include "app/ui/table.h"
#include "till.h"

#include <QCalendarWidget>
#include <QComboBox>
#include <QSignalSpy>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

struct Desk : Till
{
    explicit Desk(bool owner = false) : Till(owner)
    {
        shop.clock->t = QDateTime({2026, 12, 23}, {13, 20});
        (void)shop.context->settings().setReceipt({u"POS-58"_s, 58, true});
    }
    qint64 sell(const char *key, Milli qty, PayMethod method = PayMethod::Cash)
    {
        Cart cart = Cart::fresh();
        cart.lines << CartLine{shop.id(key), shop.item(key).base().id, qty};
        const auto total = shop.context->sales().price(cart).total;
        const auto sold = shop.context->sales().finalize(cart, {method, method == PayMethod::Cash ? total : 0}, {total}, {shop.cashier().id});
        if (!sold.ok())
            qFatal("Penjualan contoh gagal");
        return sold.value().saleId;
    }
    void open()
    {
        window.go(Page::History);
        history = window.findChild<HistoryScreen *>();
        table = get<DataTable>("history.table");
        preview = get<ReceiptView>("history.preview");
    }
    QStringList numbers()
    {
        QStringList list;
        for (int i = 0; table->isVisible() && i < table->rowCount(); ++i)
            list << table->textAt(i, 1);
        return list;
    }
    QString paperText() { return preview->accessibleDescription(); }

    HistoryScreen *history = nullptr;
    DataTable *table = nullptr;
    ReceiptView *preview = nullptr;
};

} // namespace

class TstUiHistory : public QObject
{
    Q_OBJECT
private slots:
    void daftarHariIni_danCari()
    {
        Desk desk;
        desk.sell("telur", 500);
        desk.sell("mi", 2000, PayMethod::Qris);
        desk.sell("minyak", 1000);
        desk.open();
        QCOMPARE(desk.numbers(), (QStringList{u"0003"_s, u"0002"_s, u"0001"_s}));
        QCOMPARE(desk.table->textAt(1, 0), u"13.20"_s);
        QCOMPARE(desk.table->textAt(1, 2), u"Mi goreng instan"_s);
        QCOMPARE(desk.table->textAt(1, 3), u"QRIS"_s);
        QCOMPARE(desk.table->textAt(1, 4), u"7.000"_s);
        QCOMPARE(desk.table->textAt(1, 5), u"Lunas"_s);
        QVERIFY(visibleTexts(desk.history).contains(u"Struk 0003"_s));

        auto *search = desk.get<QLineEdit>("history.search");
        typeInto(search, u"0002"_s);
        QCOMPARE(desk.numbers(), QStringList{u"0002"_s});
        QVERIFY(visibleTexts(desk.history).contains(u"Struk 0002"_s));
        typeInto(search, u"telur"_s);
        QCOMPARE(desk.numbers(), QStringList{u"0001"_s});
        typeInto(search, u"kecap"_s);
        QVERIFY(desk.numbers().isEmpty());
        QVERIFY(visibleTexts(desk.history).contains(u"Transaksi tidak ditemukan"_s));
        QVERIFY(!desk.get<Button>("history.reprint")->isVisible());
    }

    void pencarianBaru_memilihYangTeratas()
    {
        Desk desk;
        for (const auto *key : {"mi", "telur", "mi", "telur"})
            desk.sell(key, 1000);
        desk.open();
        QTest::mouseClick(desk.table->viewport(), Qt::LeftButton, {}, desk.table->visualRect(desk.table->model()->index(3, 1)).center());
        QVERIFY(visibleTexts(desk.history).contains(u"Struk 0001"_s));
        typeInto(desk.get<QLineEdit>("history.search"), u"mi"_s);
        QCOMPARE(desk.numbers(), (QStringList{u"0003"_s, u"0001"_s}));
        QVERIFY(visibleTexts(desk.history).contains(u"Struk 0003"_s));
    }

    void returHariLain_disebutStruknya()
    {
        Desk desk(true);
        const auto first = desk.sell("mi", 5000), second = desk.sell("teh", 2000), third = desk.sell("kopi", 1000);
        const auto give = [&](qint64 sale) {
            auto &returns = desk.shop.context->returns();
            QVERIFY(returns.save({sale, {{returns.lines(sale).first().saleLineId, 1000}}}, {desk.shop.owner().id}).ok());
        };
        const auto summary = [&] {
            desk.open();
            const auto all = visibleTexts(desk.history).filter(u"omzet"_s);
            return all.isEmpty() ? QString() : all.first();
        };
        desk.shop.clock->t = QDateTime({2026, 12, 24}, {8, 0});
        const auto today = desk.sell("beras", 2000);
        give(today);
        QCOMPARE(summary(), u"1 transaksi, omzet Rp15.000, retur Rp15.000"_s);
        give(first);
        QCOMPARE(summary(), u"1 transaksi, omzet Rp11.500, retur Rp18.500, termasuk struk 0001 (23/12/2026)"_s);
        give(second);
        give(third);
        QCOMPARE(summary(), u"1 transaksi, omzet \u2212Rp8.500, retur Rp38.500, termasuk 3 struk dari hari lain"_s);
    }

    void scan_tidakMenggantiPilihannya()
    {
        Desk desk;
        for (const int hour : {8, 10, 11, 12, 13}) {
            desk.shop.clock->t = QDateTime({2026, 12, 23}, {hour, 5});
            desk.sell("mi", 1000);
        }
        desk.open();
        auto *search = desk.get<QLineEdit>("history.search");
        for (const bool searching : {false, true}) {
            for (int row = 0; row < 5; ++row) {
                QTest::mouseClick(desk.table->viewport(), Qt::LeftButton, {}, desk.table->visualRect(desk.table->model()->index(row, 1)).center());
                if (searching)
                    search->setFocus();
                const auto before = desk.table->selected();
                for (const int unit : {0, 1})
                    desk.scan(desk.barcode("mi", unit));
                QCOMPARE(desk.table->selected(), before);
                QVERIFY(search->text().isEmpty());
            }
        }
    }

    void kemarin_danPilihTanggal()
    {
        Desk desk;
        desk.shop.clock->t = QDateTime({2026, 12, 20}, {9, 0});
        desk.sell("mi", 1000);
        desk.shop.clock->t = QDateTime({2026, 12, 22}, {9, 0});
        desk.sell("telur", 1000);
        desk.shop.clock->t = QDateTime({2026, 12, 23}, {9, 0});
        desk.open();
        QVERIFY(desk.numbers().isEmpty());
        QVERIFY(visibleTexts(desk.history).contains(u"Belum ada transaksi di tanggal ini"_s));
        clickOn(desk.get<Button>("history.yesterday"));
        QCOMPARE(desk.table->textAt(0, 2), u"Telur ayam"_s);

        whenDialog([](Dialog *dialog) {
            auto *calendar = find<QCalendarWidget>(dialog, u"date.calendar"_s);
            QCOMPARE(calendar->selectedDate(), QDate(2026, 12, 22));
            QCOMPARE(calendar->maximumDate(), QDate(2026, 12, 23));
            calendar->setSelectedDate({2026, 12, 20});
            clickOn(find<Button>(dialog, u"date.show"_s));
        });
        clickOn(desk.get<Button>("history.pick"));
        QCOMPARE(desk.table->textAt(0, 2), u"Mi goreng instan"_s);
        QCOMPARE(desk.get<Button>("history.pick")->label(), u"20/12/2026"_s);
        QVERIFY(desk.get<Button>("history.pick")->isChecked());

        desk.window.go(Page::Cashier);
        desk.window.go(Page::History);
        QVERIFY(desk.get<Button>("history.today")->isChecked());
        QCOMPARE(desk.get<Button>("history.pick")->label(), u"Pilih tanggal"_s);
    }

    void jamPernahTerlaluMaju_transaksinyaBisaDibuka()
    {
        Desk desk(true);
        const QDate ahead(2027, 1, 23);
        desk.shop.clock->t = QDateTime(ahead, {9, 0});
        desk.sell("mi", 1000);
        desk.shop.clock->t = QDateTime({2026, 12, 23}, {13, 20});
        desk.open();
        QCOMPARE(desk.numbers(), QStringList());
        whenDialog([&](Dialog *dialog) {
            auto *calendar = find<QCalendarWidget>(dialog, u"date.calendar"_s);
            QCOMPARE(calendar->maximumDate(), ahead);
            QCOMPARE(calendar->selectedDate(), QDate(2026, 12, 23));
            calendar->setSelectedDate(ahead);
            clickOn(find<Button>(dialog, u"date.show"_s));
        });
        clickOn(desk.get<Button>("history.pick"));
        QCOMPARE(desk.numbers(), QStringList{u"0001"_s});
        QVERIFY(desk.get<Button>("history.void")->isVisible());
    }

    void pratinjau_duaLebar()
    {
        Desk desk;
        const auto id = desk.sell("telur", 500);
        desk.open();
        auto expected = *desk.shop.context->sales().receipt(id);
        expected.copy = true;
        auto *width = desk.get<Segmented>("history.paper");
        QCOMPARE(width->current(), 0);
        QCOMPARE(desk.paperText(), ReceiptPainter(expected, 58).lines().join(u'\n'));
        const auto narrow = desk.preview->sizeHint();
        clickOn(width->button(1));
        QCOMPARE(desk.paperText(), ReceiptPainter(expected, 80).lines().join(u'\n'));
        QVERIFY(desk.preview->sizeHint().width() > narrow.width());
        QVERIFY(desk.preview->width() <= desk.preview->parentWidget()->width());
    }

    void cetakUlang_bertandaSalinan()
    {
        Desk desk;
        desk.sell("telur", 500);
        desk.open();
        clickOn(desk.get<Segmented>("history.paper")->button(1));
        clickOn(desk.get<Button>("history.reprint"));
        QCOMPARE(desk.shop.printed.size(), 1);
        QVERIFY(desk.shop.printed[0].copy);
        QCOMPARE(desk.shop.printedPaper, QList{80});
        QCOMPARE(toastText(&desk.window), u"Struk 0001 dikirim ke printer."_s);
    }

    void cetakUlang_setelahGagal_bukanSalinan()
    {
        Desk desk;
        const auto id = desk.sell("telur", 500);
        desk.shop.context->printer().markUnprinted(id);
        desk.open();
        QVERIFY(!desk.paperText().contains(u"Salinan"_s));
        clickOn(desk.get<Button>("history.reprint"));
        QVERIFY(!desk.shop.printed[0].copy);
        QTRY_VERIFY(desk.paperText().contains(u"Salinan"_s));
    }

    void cetakUlang_tanpaPrinter()
    {
        for (const bool owner : {false, true}) {
            Desk desk(owner);
            desk.sell("telur", 500);
            (void)desk.shop.context->settings().setReceipt({});
            desk.open();
            clickOn(desk.get<Button>("history.reprint"));
            QVERIFY(desk.shop.printed.isEmpty());
            QCOMPARE(toastText(&desk.window), owner ? u"Printer belum dipilih. Pilih dulu lewat Pengaturan."_s
                                                    : u"Printer belum dipilih. Minta Pemilik memilihnya lewat Pengaturan."_s);
        }
    }

    void cetakUlang_gagal_sebabnyaDisebut()
    {
        Desk desk;
        desk.sell("telur", 500);
        desk.shop.printError = Error{ErrorCode::PrintFailed};
        desk.open();
        clickOn(desk.get<Button>("history.reprint"));
        QTRY_COMPARE(toastText(&desk.window), u"Struk belum tercetak. Cek kabel dan kertas printer, lalu cetak ulang."_s);
    }

    void simpanPdf_namaBerkas()
    {
        Desk desk;
        desk.sell("telur", 500);
        desk.sell("mi", 1000);
        desk.open();
        QString suggested;
        desk.history->setPathChooser([&](const QString &name) {
            suggested = name;
            return desk.shop.dir.filePath(u"hasil.pdf"_s);
        });
        clickOn(desk.get<Button>("history.pdf"));
        QCOMPARE(suggested, u"Struk 2026-12-23 0002.pdf"_s);
        QVERIFY(QFileInfo(desk.shop.dir.filePath(u"hasil.pdf"_s)).size() > 1000);
        QCOMPARE(toastText(&desk.window), u"Struk 0002 disimpan sebagai PDF."_s);

        desk.history->setPathChooser([&](const QString &) { return desk.shop.dir.filePath(u"tidak/ada.pdf"_s); });
        clickOn(desk.get<Button>("history.pdf"));
        QCOMPARE(toastText(&desk.window), u"Belum tersimpan. Cek ruang disk, lalu coba lagi."_s);
        desk.history->setPathChooser([](const QString &) { return QString(); });
        clickOn(desk.get<Button>("history.pdf"));
    }

    void batalkan_olehKasir()
    {
        Desk desk;
        desk.sell("telur", 500);
        desk.sell("minyak", 2000);
        const auto stock = desk.shop.item("minyak").stockQty;
        desk.open();
        desk.shop.clock->t = QDateTime({2026, 12, 23}, {13, 26});
        whenDialog([](Dialog *dialog) {
            const auto texts = visibleTexts(dialog).join(u'\n');
            QVERIFY(texts.contains(u"Batalkan transaksi 0002?"_s));
            QVERIFY(texts.contains(u"Stok 1 barang kembali dan Rp44.000 tidak dihitung di laporan. Catatan transaksinya tetap ada."_s));
            QVERIFY(texts.contains(u"Kembalikan uang tunai Rp44.000 ke pembeli."_s));
            QVERIFY(!dialog->findChild<Segmented *>(u"void.refund"_s)->isVisible());
            auto *pin = find<PinEdit>(dialog, u"void.pin"_s);
            typeInto(pin, u"9999"_s);
            clickOn(find<Button>(dialog, u"void.confirm"_s));
            QCOMPARE(dialog->error(), u"PIN salah. Sisa 4 percobaan."_s);
            typeInto(pin, u"1234"_s);
            clickOn(find<Button>(dialog, u"void.confirm"_s));
        });
        clickOn(desk.get<Button>("history.void"));
        QCOMPARE(desk.table->textAt(0, 5), u"Batal"_s);
        QCOMPARE(desk.table->selected(), desk.table->idAt(0));
        QCOMPARE(desk.shop.item("minyak").stockQty, stock + 2000);
        QVERIFY(!desk.get<Button>("history.void")->isVisible());
        const auto texts = visibleTexts(desk.history);
        QVERIFY(texts.contains(u"Dibatalkan 13.26 oleh Rina, izin Bu Siti"_s));
        QVERIFY(texts.contains(u"Alasan: Salah barang. Stok sudah kembali. Uang Rp44.000 dikembalikan tunai."_s));
        QVERIFY(desk.paperText().contains(u"Transaksi dibatalkan 13.26"_s));
        QCOMPARE(toastText(&desk.window), u"Transaksi 0002 dibatalkan. Kembalikan uang tunai Rp44.000 ke pembeli."_s);
    }

    void batalkan_olehPemilikSendiri()
    {
        Desk desk;
        desk.sell("telur", 500);
        desk.window.enter(desk.shop.owner());
        desk.open();
        whenDialog([](Dialog *dialog) { clickOn(find<Button>(dialog, u"void.confirm"_s)); });
        clickOn(desk.get<Button>("history.void"));
        const auto texts = visibleTexts(desk.history).join(u'\n');
        QVERIFY2(texts.contains(u"oleh Bu Siti"_s) && !texts.contains(u"izin"_s), qPrintable(texts));
    }

    void batalkan_enterDuaKali_belumBatal()
    {
        Desk desk(true);
        const auto id = desk.sell("minyak", 2000);
        desk.open();
        auto *button = desk.get<Button>("history.void");
        button->setFocus(Qt::TabFocusReason);
        const auto enter = [&](int gap) { desk.press(Qt::Key_Return, u"\r"_s, gap); };
        whenDialog([&](Dialog *d) {
            desk.target = d->windowHandle();
            enter(150);
            desk.press(Qt::Key_Down, {}, 300);
            enter(300);
            QVERIFY(d->isVisible());
            QVERIFY(!desk.shop.context->sales().receipt(id)->voidedAt);
            find<Button>(d, u"void.confirm"_s)->setFocus(Qt::TabFocusReason);
            enter(300);
            desk.target = nullptr;
        });
        enter(300);
        QVERIFY(desk.shop.context->sales().receipt(id)->voidedAt);
        QCOMPARE(desk.shop.context->sales().receipt(id)->voidReason, std::optional(VoidReason::CustomerCancelled));
    }

    void cetakUlang_klikDuaKali()
    {
        const HumanClicks clicks;
        Desk desk;
        QVERIFY(desk.shop.context->settings().setReceipt({u"POS-58"_s, 58, false}).ok());
        desk.add("mi");
        desk.shortcut(Qt::Key_F12);
        desk.shortcut(Qt::Key_Return);
        desk.shop.printDelayMs = 900;
        desk.open();
        clicks.wait();
        QSignalSpy done(&desk.shop.context->printer(), &ReceiptPrinter::finished);
        const auto where = middleOf(desk.get<Button>("history.reprint"));
        clickAt(where);
        clickAt(where);
        clicks.wait();
        QVERIFY(done.isEmpty());
        clickAt(where);
        QTRY_COMPARE_WITH_TIMEOUT(done.size(), 2, 5000);
        QCOMPARE(desk.shop.printed.size(), 2);
        QVERIFY(!desk.shop.printed[0].copy);
        QVERIFY(desk.shop.printed[1].copy);
    }

    void batalkan_qrisMemilihCaraKembali()
    {
        Desk desk(true);
        const auto id = desk.sell("deterjen", 1000, PayMethod::Qris);
        desk.open();
        whenDialog([](Dialog *dialog) {
            QVERIFY(visibleTexts(dialog).join(u'\n').contains(u"Kembalikan Rp21.000 ke pembeli lewat"_s));
            QVERIFY(!dialog->findChild<PinEdit *>(u"void.pin"_s));
            auto *refund = find<Segmented>(dialog, u"void.refund"_s);
            QVERIFY(refund->isVisible());
            QCOMPARE(refund->button(0)->label(), u"Tunai"_s);
            QCOMPARE(refund->button(1)->label(), u"Transfer"_s);
            clickOn(refund->button(1));
            find<QComboBox>(dialog, u"void.reason"_s)->setCurrentIndex(1);
            clickOn(find<Button>(dialog, u"void.confirm"_s));
        });
        clickOn(desk.get<Button>("history.void"));
        Query saved(desk.shop.context->db(), u"SELECT refund_method, reason FROM voids WHERE sale_id = ?"_s, {id});
        QVERIFY(saved.next());
        QCOMPARE(saved.i32(0), int(PayMethod::Transfer));
        QCOMPARE(saved.i32(1), int(VoidReason::CustomerCancelled));
        QVERIFY(visibleTexts(desk.history).join(u'\n').contains(u"Uang Rp21.000 dikembalikan lewat transfer."_s));
    }

    void batalkan_alasanLainWajibDitulis()
    {
        Desk desk(true);
        desk.sell("telur", 500);
        desk.open();
        whenDialog([](Dialog *dialog) {
            auto *note = find<QLineEdit>(dialog, u"void.note"_s);
            QVERIFY(!note->isVisible());
            find<QComboBox>(dialog, u"void.reason"_s)->setCurrentIndex(3);
            QVERIFY(note->isVisible());
            clickOn(find<Button>(dialog, u"void.confirm"_s));
            QCOMPARE(dialog->error(), u"Tulis alasannya."_s);
            QCOMPARE(dialog->focusWidget(), note);
            typeInto(note, u"Barang rusak"_s);
            clickOn(find<Button>(dialog, u"void.confirm"_s));
        });
        clickOn(desk.get<Button>("history.void"));
        QVERIFY(visibleTexts(desk.history).join(u'\n').contains(u"Alasan: Barang rusak. Stok sudah kembali."_s));
    }

    void ringkasan_samaDenganLaporan()
    {
        Desk desk;
        desk.shop.sampleDay();
        desk.window.enter(desk.shop.owner());
        desk.open();
        QVERIFY(visibleTexts(desk.history).contains(u"5 transaksi, omzet Rp562.000, 1 batal, retur Rp16.000"_s));
    }

    void kasirTidakMelihatOmzet()
    {
        Desk desk;
        desk.sell("telur", 500);
        const auto voided = desk.sell("mi", 1000);
        desk.sell("minyak", 1000);
        QVERIFY(desk.shop.context->sales().voidSale(voided, VoidReason::WrongItem, {}, PayMethod::Cash, {desk.shop.owner().id, desk.shop.owner().id}).ok());
        desk.open();
        QVERIFY(!visibleTexts(desk.history).join(u'\n').contains(u"omzet"_s, Qt::CaseInsensitive));
        QVERIFY(!visibleTexts(desk.history).join(u'\n').contains(u"37.000"_s));
        desk.window.enter(desk.shop.owner());
        desk.window.go(Page::History);
        QVERIFY(visibleTexts(desk.history).contains(u"2 transaksi, omzet Rp37.000, 1 batal"_s));
    }

    void transaksiBaru_pilihanTidakBerganti()
    {
        Desk desk;
        desk.sell("telur", 500);
        const auto second = desk.sell("mi", 1000);
        desk.open();
        desk.table->select(second);
        desk.sell("minyak", 1000);
        clickOn(desk.get<Button>("history.today"));
        QCOMPARE(desk.numbers().size(), 3);
        QCOMPARE(desk.table->selected(), second);
        QVERIFY(visibleTexts(desk.history).contains(u"Struk 0002"_s));
    }
};

KS_UI_TEST_MAIN(TstUiHistory)
#include "tst_ui_history.moc"
