#include "app/receipt/receiptview.h"
#include "app/screens/history.h"
#include "app/ui/table.h"
#include "till.h"

#include <QComboBox>
#include <QScrollArea>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

bool says(const QWidget *where, const QString &text)
{
    return visibleTexts(where).join(u'\n').contains(text);
}
struct Desk : Till
{
    explicit Desk(bool owner = false) : Till(owner), day(shop.sampleDay(SampleDay::WithoutReturn))
    {
        window.go(Page::History);
        history = window.findChild<HistoryScreen *>();
        table = get<DataTable>("history.table");
    }
    void open(qint64 saleId)
    {
        for (int row = 0; row < table->rowCount(); ++row) {
            if (table->idAt(row) == saleId)
                QTest::mouseClick(table->viewport(), Qt::LeftButton, {}, table->visualRect(table->model()->index(row, 1)).center());
        }
        QCOMPARE(table->selected(), std::optional(saleId));
    }
    QString status(qint64 saleId)
    {
        for (int row = 0; row < table->rowCount(); ++row) {
            if (table->idAt(row) == saleId)
                return table->textAt(row, 5);
        }
        return {};
    }
    QString paper() { return get<ReceiptView>("history.preview")->accessibleDescription().simplified(); }
    Milli stock(const char *key) const { return shop.item(key).stockQty; }

    SampleDay day;
    HistoryScreen *history;
    DataTable *table;
};

void reason(Dialog *dialog, int index)
{
    find<QComboBox>(dialog, u"return.reason"_s)->setCurrentIndex(index);
}

} // namespace

class TstUiReturns : public QObject
{
    Q_OBJECT
private slots:
    void sebagian_olehKasir()
    {
        Desk desk;
        desk.open(desk.day.dus);
        const auto before = desk.stock("mi");
        whenDialog([](Dialog *dialog) {
            QVERIFY(says(dialog, u"Retur barang dari 0005?"_s));
            QVERIFY(says(dialog, u"Mi goreng instan, 1 dus"_s));
            QVERIFY(says(dialog, u"dari 40 pcs"_s));
            QVERIFY(!says(dialog, u"omzet"_s));
            auto *save = find<Button>(dialog, u"return.confirm"_s);
            auto *qty = find<QtyEdit>(dialog, u"return.line0"_s);
            QCOMPARE(dialog->focusWidget(), qty);
            clickOn(save);
            QCOMPARE(dialog->error(), u"Isi dulu banyaknya barang yang dikembalikan."_s);
            typeInto(qty, u"5"_s);
            QVERIFY(says(dialog, u"Kembalikan uang tunai Rp16.000 ke pembeli."_s));
            clickOn(save);
            QCOMPARE(dialog->error(), u"Pilih alasannya dulu."_s);
            reason(dialog, 1);
            QVERIFY(says(dialog, u"Barangnya masuk stok lagi dan bisa dijual."_s));
            typeInto(find<PinEdit>(dialog, u"return.pin"_s), u"0000"_s);
            clickOn(save);
            QVERIFY(dialog->error().startsWith(u"PIN salah."_s));
            QCOMPARE(qty->text(), u"5"_s);
            typeInto(find<PinEdit>(dialog, u"return.pin"_s), u"1234"_s);
            clickOn(save);
        });
        clickOn(desk.get<Button>("history.return"));
        QCOMPARE(desk.status(desk.day.dus), u"Retur 16.000"_s);
        QCOMPARE(desk.stock("mi"), before + 5000);
        QCOMPARE(toastText(&desk.window), u"Retur dari 0005 tersimpan. Kembalikan uang tunai Rp16.000 ke pembeli."_s);
        const auto saved = desk.shop.context->sales().receipt(desk.day.dus)->returns.first();
        QCOMPARE(saved.by, u"Rina"_s);
        QCOMPARE(saved.allowedBy, u"Bu Siti"_s);
        QVERIFY(desk.paper().contains(u"Retur 5 pcs Mi goreng instan"_s));
    }

    void semua_satuTekan()
    {
        Desk desk(true);
        desk.shop.context->user = desk.shop.owner();
        desk.open(desk.day.dus);
        whenDialog([](Dialog *dialog) {
            QVERIFY(!dialog->findChild<PinEdit *>());
            QVERIFY(says(dialog, u"omzet hari ini berkurang"_s));
            clickOn(find<Button>(dialog, u"return.all0"_s));
            QCOMPARE(find<QtyEdit>(dialog, u"return.line0"_s)->value(), std::optional<Milli>(40'000));
            reason(dialog, 2);
            find<Segmented>(dialog, u"return.refund"_s)->button(1)->click();
            QVERIFY(says(dialog, u"Kembalikan Rp128.000 ke pembeli lewat transfer."_s));
            clickOn(find<Button>(dialog, u"return.confirm"_s));
        });
        clickOn(desk.get<Button>("history.return"));
        QCOMPARE(desk.status(desk.day.dus), u"Retur 128.000"_s);
        QVERIFY(!desk.get<Button>("history.return")->isVisible());
        QVERIFY(!desk.get<Button>("history.void")->isVisible());
        QCOMPARE(desk.shop.context->reports().summary({{2026, 12, 23}, {2026, 12, 23}}).revenue, 578'000 - 128'000);
        QVERIFY(says(desk.history, u"omzet Rp450.000"_s));
    }

    void rusak()
    {
        Desk desk(true);
        desk.open(desk.day.dus);
        const auto before = desk.stock("mi");
        whenDialog([](Dialog *dialog) {
            typeInto(find<QtyEdit>(dialog, u"return.line0"_s), u"2"_s);
            reason(dialog, 0);
            QVERIFY(says(dialog, u"Barangnya tidak dijual lagi, jadi langsung dicatat Rusak."_s));
            clickOn(find<Button>(dialog, u"return.confirm"_s));
        });
        clickOn(desk.get<Button>("history.return"));
        QCOMPARE(desk.stock("mi"), before);
        const auto moves = desk.shop.context->stock().history({desk.shop.id("mi")}, 2);
        QCOMPARE(moves[0].reason, std::optional(CorrectionReason::Damaged));
        QCOMPARE(moves[1].kind, MoveKind::Return);
    }

    void alasanLain_perluDitulis()
    {
        Desk desk(true);
        desk.open(desk.day.dus);
        whenDialog([](Dialog *dialog) {
            typeInto(find<QtyEdit>(dialog, u"return.line0"_s), u"2"_s);
            QVERIFY(!find<QLineEdit>(dialog, u"return.note"_s)->isVisible());
            reason(dialog, 3);
            clickOn(find<Button>(dialog, u"return.confirm"_s));
            QCOMPARE(dialog->error(), u"Tulis alasannya."_s);
            typeInto(find<QLineEdit>(dialog, u"return.note"_s), u"Bungkusnya sobek"_s);
            clickOn(find<Button>(dialog, u"return.confirm"_s));
        });
        clickOn(desk.get<Button>("history.return"));
        QVERIFY(says(desk.history, u"Alasan: Bungkusnya sobek."_s));
    }

    void kasbon_rinciannya()
    {
        Desk desk;
        desk.open(desk.day.credit);
        whenDialog([](Dialog *dialog) {
            QVERIFY(!find<Segmented>(dialog, u"return.refund"_s)->isVisible());
            QVERIFY(says(dialog, u"Beras ramos, 5 kg"_s));
            clickOn(find<Button>(dialog, u"return.all0"_s));
            QVERIFY(says(dialog, u"Kasbon Bu Ani berkurang Rp35.000."_s));
            QVERIFY(says(dialog, u"Kembalikan uang tunai Rp40.000 ke pembeli."_s));
            reason(dialog, 1);
            typeInto(find<PinEdit>(dialog, u"return.pin"_s), u"1234"_s);
            clickOn(find<Button>(dialog, u"return.confirm"_s));
        });
        clickOn(desk.get<Button>("history.return"));
        QCOMPARE(desk.status(desk.day.credit), u"Retur 75.000"_s);
        QCOMPARE(debtOf(desk.shop.context->db(), desk.day.ani), 0);
        QVERIFY(says(desk.history, u"Uang Rp40.000 dikembalikan tunai."_s));
    }

    void kasbonDibatalkan_uangnyaTetapTerlihat()
    {
        Desk desk;
        desk.open(desk.day.credit);
        whenDialog([](Dialog *dialog) {
            QVERIFY(says(dialog, u"Kembalikan uang tunai Rp62.000 ke pembeli."_s));
            typeInto(find<PinEdit>(dialog, u"void.pin"_s), u"1234"_s);
            clickOn(find<Button>(dialog, u"void.confirm"_s));
        });
        clickOn(desk.get<Button>("history.void"));
        QCOMPARE(toastText(&desk.window), u"Transaksi 0006 dibatalkan. Kasbon Bu Ani berkurang Rp35.000. Kembalikan uang tunai Rp62.000 ke pembeli."_s);
        QVERIFY(says(desk.history, u"Alasan: Salah barang. Stok sudah kembali. Uang Rp62.000 dikembalikan tunai."_s));
    }

    void timbangan_danTerlaluBanyak()
    {
        Desk desk(true);
        desk.open(desk.day.credit);
        whenDialog([](Dialog *dialog) {
            auto *qty = find<QtyEdit>(dialog, u"return.line0"_s);
            typeInto(qty, u"0,5"_s);
            QVERIFY(says(dialog, u"Kasbon Bu Ani berkurang Rp7.500."_s));
            typeInto(qty, u"5,5"_s);
            reason(dialog, 1);
            clickOn(find<Button>(dialog, u"return.confirm"_s));
            QCOMPARE(dialog->error(), u"Beras ramos tinggal 5 kg yang bisa diretur."_s);
            typeInto(find<QtyEdit>(dialog, u"return.line1"_s), u"0,5"_s);
            typeInto(qty, u"1"_s);
            clickOn(find<Button>(dialog, u"return.confirm"_s));
            QCOMPARE(dialog->error(), u"Banyaknya belum benar."_s);
            clickOn(dialog->back());
        });
        clickOn(desk.get<Button>("history.return"));
        QCOMPARE(desk.status(desk.day.credit), u"Kasbon"_s);
    }

    void setelahRetur()
    {
        Desk desk;
        desk.shop.context->user = desk.shop.cashier();
        desk.shop.clock->t = QDateTime({2026, 12, 23}, {17, 0});
        const auto line = desk.shop.context->returns().lines(desk.day.dus).first().saleLineId;
        const Actor allowed{desk.shop.cashier().id, desk.shop.owner().id};
        QVERIFY(desk.shop.context->returns().save({desk.day.dus, {{line, 5000}}, ReturnReason::WrongItem}, allowed).ok());
        desk.window.go(Page::Cashier);
        desk.window.go(Page::History);
        desk.open(desk.day.dus);
        QVERIFY(!desk.get<Button>("history.void")->isVisible());
        QVERIFY(desk.get<Button>("history.return")->isVisible());
        QVERIFY(says(desk.history, u"Retur Rp16.000, 17.00 oleh Rina, izin Bu Siti"_s));
        QVERIFY(says(desk.history, u"Alasan: Salah barang."_s));
        QVERIFY(says(desk.history, u"Transaksi yang sudah punya retur tidak bisa dibatalkan, hanya bisa diretur sisanya."_s));
        whenDialog([](Dialog *dialog) {
            QVERIFY(says(dialog, u"dari 35 pcs, 5 sudah kembali"_s));
            clickOn(dialog->back());
        });
        clickOn(desk.get<Button>("history.return"));
        desk.open(desk.day.qris);
        QVERIFY(desk.get<Button>("history.void")->isVisible());
        QVERIFY(!says(desk.history, u"sudah punya retur"_s));
        desk.open(3);
        QVERIFY(!desk.get<Button>("history.return")->isVisible());
    }

    void barangBanyak_tombolnyaTetapTerlihat()
    {
        Desk desk(true);
        desk.window.resize(1280, 640);
        auto &context = *desk.shop.context;
        Cart cart = Cart::fresh();
        for (const auto &item : context.catalog().search({}, {})) {
            if (item.stockQty >= 1000)
                cart.lines << CartLine{item.id, item.base().id, 1000};
        }
        QVERIFY(cart.lines.size() > 20);
        const auto total = context.sales().price(cart).total;
        const auto sale = context.sales().finalize(cart, {PayMethod::Cash, total}, {total}, {desk.shop.cashier().id}).value();
        desk.window.go(Page::Cashier);
        desk.window.go(Page::History);
        desk.open(sale.saleId);
        whenDialog([&](Dialog *dialog) {
            QVERIFY(desk.window.geometry().contains(dialog->frameGeometry().adjusted(20, 20, -20, -20)));
            auto *last = find<QtyEdit>(dialog, u"return.line%1"_s.arg(cart.lines.size() - 1));
            QVERIFY(!seenWhole(last));
            QVERIFY(seenWhole(find<Button>(dialog, u"return.confirm"_s)));
            last->setFocus();
            QTRY_VERIFY(seenWhole(last));
            clickOn(dialog->back());
        });
        clickOn(desk.get<Button>("history.return"));
    }

    void jamMundur_ditanyaDulu()
    {
        Desk desk;
        desk.shop.clock->t = desk.shop.clock->t.addDays(-300);
        desk.open(desk.day.dus);
        const auto before = desk.stock("mi");
        for (const bool keep : {false, true}) {
            whenDialog([&](Dialog *dialog) {
                typeInto(find<QtyEdit>(dialog, u"return.line0"_s), u"5"_s);
                reason(dialog, 1);
                typeInto(find<PinEdit>(dialog, u"return.pin"_s), u"1234"_s);
                whenDialog([keep](Dialog *question) {
                    QVERIFY(says(question, u"Jam komputer mundur"_s));
                    clickOn(keep ? find<Button>(question, u"dialog.action"_s) : question->back());
                });
                clickOn(find<Button>(dialog, u"return.confirm"_s));
                if (!keep) {
                    QCOMPARE(dialog->error(), u"Jam komputer mundur. Betulkan jam Windows dulu."_s);
                    clickOn(dialog->back());
                }
            });
            clickOn(desk.get<Button>("history.return"));
            QCOMPARE(desk.stock("mi"), keep ? before + 5000 : before);
        }
    }

    void klikDuaKali_satuRetur()
    {
        Desk desk(true);
        desk.open(desk.day.dus);
        whenDialog([](Dialog *dialog) {
            typeInto(find<QtyEdit>(dialog, u"return.line0"_s), u"5"_s);
            reason(dialog, 1);
            auto *save = find<Button>(dialog, u"return.confirm"_s);
            save->click();
            save->click();
        });
        clickOn(desk.get<Button>("history.return"));
        QCOMPARE(desk.shop.context->returns().lines(desk.day.dus).first().returnedQty, 5000);
    }

    void cetakUlang_memuatRetur()
    {
        Desk desk(true);
        QVERIFY(desk.shop.context->settings().setReceipt({u"POS-58"_s, 58, true}).ok());
        desk.shop.clock->t = QDateTime({2026, 12, 24}, {9, 0});
        const auto line = desk.shop.context->returns().lines(desk.day.dus).first().saleLineId;
        QVERIFY(desk.shop.context->returns().save({desk.day.dus, {{line, 5000}}, ReturnReason::WrongItem}, {desk.shop.owner().id}).ok());
        desk.window.go(Page::Cashier);
        desk.window.go(Page::History);
        clickOn(desk.get<Button>("history.yesterday"));
        desk.open(desk.day.dus);
        QVERIFY(desk.paper().contains(u"24/12/2026"_s));
        clickOn(desk.get<Button>("history.reprint"));
        QTRY_COMPARE(desk.shop.printed.size(), 1);
        QCOMPARE(desk.shop.printed.first().returns.size(), 1);
        QVERIFY(says(desk.history, u"Retur Rp16.000, 24/12/2026 09.00 oleh Bu Siti"_s));
    }
};

KS_UI_TEST_MAIN(TstUiReturns)
#include "tst_ui_returns.moc"
