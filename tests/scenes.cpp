#include "scenes.h"

#include "app/charts/barchart.h"
#include "app/dialogs/restorebackup.h"
#include "app/dialogs/shortcuts.h"
#include "app/google/googlesheets.h"
#include "app/mainwindow.h"
#include "app/receipt/receiptpainter.h"
#include "app/receipt/windowsprinting.h"
#include "app/settings/receiptpage.h"
#include "app/backupscheduler.h"
#include "app/screens/cashier.h"
#include "app/screens/history.h"
#include "app/screens/itemform.h"
#include "app/screens/items.h"
#include "app/screens/login.h"
#include "app/screens/rack.h"
#include "app/screens/setup.h"
#include "app/screens/stockscreen.h"
#include "app/startup.h"
#include "app/ui/imagepicker.h"
#include "app/ui/controls.h"
#include "app/ui/pinpad.h"
#include "app/ui/rail.h"
#include "app/ui/table.h"
#include "app/ui/toast.h"
#include "app/ui/welcome.h"
#include "fakegoogle.h"
#include "uisupport.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QPainter>
#include <QVBoxLayout>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

SceneOptions g_options;
const UiShop *g_shop = nullptr;

void settle()
{
    for (int i = 0; i < 5; ++i) {
        QCoreApplication::sendPostedEvents();
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    }
}

void present(QWidget &window, const QSize &size)
{
    window.setAttribute(Qt::WA_DontShowOnScreen);
    window.resize(size);
    window.show();
    settle();
}

void save(QWidget &window, const QString &name, const QList<QWidget *> &above = {})
{
    settle();
    if (g_options.look)
        g_options.look(name, window, above, *g_shop);
    if (g_options.folder.isEmpty())
        return;
    QPixmap picture = window.grab();
    QPainter p(&picture);
    for (auto *dialog : above)
        p.drawPixmap(dialog->mapToGlobal(QPoint(0, 0)) - window.mapToGlobal(QPoint(0, 0)), dialog->grab());
    p.end();
    picture.save(g_options.folder + u'/' + name + u".png"_s);
}

void gallery()
{
    UiShop shop;
    g_shop = &shop;
    MainWindow window(*shop.context);
    window.enter(shop.owner());
    window.findChild<Rail *>()->setBadge(Page::Items, 6);
    present(window, g_options.size);

    auto *board = new QWidget(&window);
    board->setGeometry(130, 20, 780, 640);
    auto *rows = new QVBoxLayout(board);
    const auto row = [&](std::initializer_list<QWidget *> widgets) {
        auto *line = new QHBoxLayout;
        for (auto *w : widgets)
            line->addWidget(w);
        line->addStretch();
        rows->addLayout(line);
    };
    auto *go = new Button(u"Bayar"_s, nullptr, Button::Kind::Go);
    go->setKeyHint(u"F12"_s);
    go->setMinimumWidth(396);
    auto *off = new Button(u"Bayar"_s, nullptr, Button::Kind::Go);
    off->setEnabled(false);
    off->setMinimumWidth(200);
    row({go, off});
    auto *hold = new Button(u"Tahan"_s);
    hold->setKeyHint(u"F6"_s);
    auto *locked = new Button(u"Batalkan transaksi"_s, nullptr, Button::Kind::Danger);
    locked->setLocked(true);
    row({hold, new Button(u"Impor"_s, nullptr, Button::Kind::White), new Button(u"Tambah barang"_s, nullptr, Button::Kind::Main), locked,
         new Button(u"Batalkan transaksi"_s, nullptr, Button::Kind::DangerFill)});
    auto *chosen = new Button(u"Sering dibeli"_s, nullptr, Button::Kind::Chip);
    chosen->setChecked(true);
    auto *sembako = new Button(u"Sembako"_s, nullptr, Button::Kind::Chip);
    sembako->setChipColor(theme::categoryColor(0));
    auto *minuman = new Button(u"Minuman"_s, nullptr, Button::Kind::Chip);
    minuman->setChipColor(theme::categoryColor(1));
    row({chosen, sembako, minuman, new Button(u"Uang pas"_s, nullptr, Button::Kind::Quick)});
    auto *ways = new Segmented;
    ways->setOptions({u"Tunai"_s, u"QRIS"_s, u"Transfer"_s});
    ways->setFixedWidth(396);
    row({ways});
    auto *search = new SearchField(SearchField::Look::Scan, u"F2"_s);
    search->edit()->setPlaceholderText(u"Scan barcode atau cari barang"_s);
    search->setFixedWidth(700);
    row({search});
    auto *money = new MoneyEdit;
    money->setValue(125000);
    auto *field = new Field(u"Harga jual"_s, money);
    auto *wrong = new Field(u"Nama barang"_s, new QLineEdit);
    wrong->setError(u"Nama belum diisi."_s);
    auto *combo = new QComboBox;
    combo->addItems({u"Sembako"_s, u"Minuman"_s});
    row({field, wrong, new Field(u"Kategori"_s, combo)});
    auto *check = new QCheckBox(u"Kode ini sudah saya catat"_s);
    check->setChecked(true);
    row({check, new QCheckBox(u"Belum dicentang"_s)});
    rows->addWidget(new PinPad);
    board->show();
    toast(&window, u"Stok Air mineral 600 ml tinggal 4 botol."_s);
    save(window, u"galeri"_s);

    Dialog dialog(&window, u"Batalkan transaksi 0047?"_s);
    dialog.setAttribute(Qt::WA_DontShowOnScreen);
    dialog.addText(u"Stok 3 barang kembali dan Rp105.000 tidak dihitung di laporan. Catatan transaksinya tetap ada."_s);
    auto *pin = new QLineEdit;
    pin->setProperty("size", "large");
    dialog.addWidget(new Field(u"PIN Pemilik"_s, pin));
    dialog.addAction(u"Batalkan transaksi"_s, Button::Kind::DangerFill);
    dialog.show();
    save(window, u"dialog"_s, {&dialog});
}

void setup()
{
    QTemporaryDir prepared;
    QImage qr(600, 600, QImage::Format_RGB32);
    qr.fill(Qt::white);
    QPainter p(&qr);
    for (int i = 0; i < 400; ++i)
        p.fillRect((i * 37 % 20) * 30, (i * 53 % 20) * 30, 30, 30, i % 2 ? Qt::black : Qt::white);
    p.end();
    qr.save(prepared.filePath(u"qris.png"_s));
    qputenv("KASIRSTOK_PREPARATION_DIR", prepared.path().toUtf8());
    UiShop source;
    source.clock->t = at("2026-12-23T14:10:00");
    const auto backup = source.context->backup().backupTo(source.dir.filePath(u"m"_s)).value();

    UiShop shop(UiShop::Fill::Nothing);
    g_shop = &shop;
    MainWindow window(*shop.context);
    window.start();
    present(window, g_options.size);
    window.findChild<Welcome *>()->hide();
    const auto press = [&](const char *name) { find<Button>(&window, QString::fromLatin1(name))->click(); };
    const auto type = [&](const char *name, const QString &text) { find<QLineEdit>(&window, QString::fromLatin1(name))->setText(text); };
    save(window, u"setup-1-bahasa"_s);
    press(uiLanguage() == u"en"_s ? "setup.language.en" : "setup.language.id");
    save(window, u"setup-2-mulai"_s);
    press("setup.restore");
    window.findChild<SetupScreen *>()->chooseBackup(backup);
    save(window, u"setup-2-pulihkan"_s);
    press("setup.back");
    press("setup.new");
    type("setup.shopName", u"Toko Berkah"_s);
    save(window, u"setup-3-toko"_s);
    press("setup.next");
    type("setup.ownerName", u"Bu Siti"_s);
    type("setup.pin", u"1234"_s);
    type("setup.pinAgain", u"1235"_s);
    press("setup.next");
    save(window, u"setup-4-pin"_s);
    type("setup.pinAgain", u"1234"_s);
    press("setup.next");
    save(window, u"setup-5-kode"_s);
    find<QCheckBox>(&window, u"setup.codeNoted"_s)->setChecked(true);
    press("setup.next");
    save(window, u"setup-6-kasir"_s);
    press("setup.skip");
    save(window, u"setup-7-printer"_s);
}

void login()
{
    UiShop shop(UiShop::Fill::People);
    g_shop = &shop;
    (void)shop.context->auth().addCashier(u"Dewi"_s, u"1111"_s, shop.context->actor());
    MainWindow window(*shop.context);
    window.start();
    present(window, g_options.size);
    window.findChild<Welcome *>()->hide();
    auto *pad = window.findChild<LoginScreen *>()->findChild<PinPad *>();
    QTest::keyClicks(pad, u"00000"_s);
    QTest::keyClick(pad, Qt::Key_Return);
    QTest::keyClicks(pad, u"12"_s);
    save(window, u"login"_s);
    for (const auto &name : {u"Dewi Kartika Anggraini"_s, u"Muhammad Rizky Pratama"_s, u"Siti Nurhaliza Rahmawati"_s, u"Bambang Sutrisno Hadi"_s})
        (void)shop.context->auth().addCashier(name, u"1111"_s, {shop.owner().id});
    window.findChild<LoginScreen *>()->refresh();
    save(window, u"login-banyak"_s);
}

void sellSome(UiShop &shop)
{
    const char *order[] = {"beras", "telur", "gula", "minyak", "mi", "teh", "kopi", "air", "gas", "galon", "kerupuk", "wafer",
                           "sabun", "deterjen", "korek", "susu"};
    auto &c = *shop.context;
    for (int i = 0; i < 16; ++i) {
        for (int k = 0; k < (16 - i) / 5 + 1; ++k) {
            Cart cart = Cart::fresh();
            const auto item = shop.item(order[i]);
            cart.lines << CartLine{item.id, item.base().id, 1000};
            const auto total = c.sales().price(cart).total;
            if (item.stockQty > 1000)
                (void)c.sales().finalize(cart, {PayMethod::Cash, total}, {total}, c.actor());
        }
    }
}

Cart mockCart(const UiShop &shop)
{
    Cart cart = Cart::fresh();
    for (const auto &[key, qty] : {std::pair{"mi", 5000}, std::pair{"telur", 500}, std::pair{"beras", 2000}, std::pair{"minyak", 1000},
                                   std::pair{"gula", 1000}, std::pair{"kopi", 1000}, std::pair{"teh", 2000}})
        cart.lines << CartLine{shop.id(key), shop.item(key).base().id, qty};
    cart.discount = 2000;
    return cart;
}

qint64 addLongItem(const UiShop &shop, const QList<ItemUnit> &units, SellKind kind, const QString &flavor = u"jeruk"_s)
{
    const Actor owner{shop.owner().id};
    auto &c = *shop.context;
    const auto id = c.catalog().saveItem({{}, u"Minuman serbuk rasa %1 dan mangga kemasan ekonomis isi 10 sachet"_s.arg(flavor), shop.item("mi").categoryId, kind, 0, units}, owner);
    if (!id.ok() || !c.stock().receive(id.value(), c.catalog().item(id.value())->base().id, 100'000, 1'250'000, owner).ok())
        qFatal("Barang contoh gagal disimpan");
    return id.value();
}

void shootDialog(QWidget &window, const QString &name, const std::function<void()> &open,
                 const std::function<void(Dialog *)> &prepare = {})
{
    whenDialog([&, name](Dialog *d) {
        if (prepare)
            prepare(d);
        save(window, name, {d});
        d->reject();
    });
    open();
}

void cashier()
{
    UiShop shop;
    g_shop = &shop;
    sellSome(shop);
    MainWindow window(*shop.context);
    window.enter(shop.cashier());
    present(window, g_options.size);
    auto *screen = window.findChild<CashierScreen *>();
    save(window, u"kasir-kosong"_s);
    auto cart = mockCart(shop);
    const auto last = cart.lines.takeLast();
    screen->setCart(cart);
    screen->addUnit(last.itemId, last.unitId);
    screen->addUnit(last.itemId, last.unitId);
    save(window, u"kasir"_s);
    const auto press = [&](const char *name) { find<Button>(&window, QString::fromLatin1(name))->click(); };
    shootDialog(window, u"kasir-berat"_s, [&] { press("cart.qty.1"); });
    shootDialog(window, u"kasir-banyaknya"_s, [&] { press("cart.qty.0"); });
    shootDialog(window, u"kasir-habis"_s, [&] { screen->addUnit(shop.id("es"), shop.item("es").base().id); });
    shootDialog(window, u"kasir-diskon"_s, [&] { press("cart.discount"); },
                [](Dialog *d) { find<MoneyEdit>(d, u"disc.value"_s)->setValue(10000); });
    (void)shop.context->drafts().hold(mockCart(shop), u"Bu Ani"_s);
    (void)shop.context->drafts().hold(mockCart(shop), {});
    shootDialog(window, u"kasir-ditahan"_s, [&] { press("cart.held"); });
    find<QLineEdit>(&window, u"cashier.search"_s)->setText(u"kecap"_s);
    save(window, u"kasir-tidakada"_s);
    screen->scan(u"8991234567890"_s);
    save(window, u"kasir-tidakdikenal"_s);
    shootDialog(window, u"kasir-pintasan"_s, [&] { showShortcuts(screen); });
    window.enter(shop.owner());
    screen->scan(u"8991234567890"_s);
    save(window, u"kasir-tidakdikenal-pemilik"_s);

    find<QLineEdit>(&window, u"cashier.search"_s)->clear();
    const auto coffee = addLongItem(shop, {{0, u"dus isi 40 bungkus"_s, 1000, true, 128'000, {}}}, SellKind::Count);
    screen->setCart(mockCart(shop));
    screen->addUnit(coffee, shop.context->catalog().item(coffee)->base().id);
    (void)shop.context->catalog().setArchived(shop.id("minyak"), true, shop.context->actor());
    screen->refresh();
    save(window, u"kasir-panjang"_s);
    (void)shop.context->drafts().hold(mockCart(shop), u"Bapak Haji Muhammad Syamsuddin RT 04 RW2"_s);
    shootDialog(window, u"kasir-ditahan-panjang"_s, [&] { press("cart.held"); });
}

void payment()
{
    UiShop shop;
    g_shop = &shop;
    sellSome(shop);
    MainWindow window(*shop.context);
    window.enter(shop.cashier());
    present(window, g_options.size);
    auto *screen = window.findChild<CashierScreen *>();
    const auto press = [&](const char *name) { find<Button>(&window, QString::fromLatin1(name))->click(); };
    const auto method = [&](int index) { find<Segmented>(&window, u"pay.method"_s)->button(index)->click(); };
    const auto received = [&](Rupiah value) { find<MoneyEdit>(&window, u"pay.received"_s)->setValue(value); };
    screen->setCart(mockCart(shop));
    press("cart.pay");
    save(window, u"bayar-pas"_s);
    received(150000);
    save(window, u"bayar-tunai"_s);
    received(100000);
    save(window, u"bayar-kurang"_s);
    received(1500000);
    save(window, u"bayar-janggal"_s);
    method(1);
    save(window, u"bayar-qris-kosong"_s);
    method(2);
    save(window, u"bayar-transfer"_s);
    press("pay.back");

    QImage picture(700, 990, QImage::Format_RGB32); // hanya contoh, bukan QRIS asli
    picture.fill(Qt::white);
    QPainter p(&picture);
    p.fillRect(0, 0, 700, 130, QColor(u"#1e6148"_s));
    for (int y = 0; y < 29; ++y) {
        for (int x = 0; x < 29; ++x) {
            if ((x * 7 + y * 13 + x * y) % 3 == 0)
                p.fillRect(60 + x * 20, 220 + y * 20, 20, 20, Qt::black);
        }
    }
    p.end();
    QByteArray png;
    QBuffer buffer(&png);
    buffer.open(QIODevice::WriteOnly);
    picture.save(&buffer, "PNG");
    (void)shop.context->settings().setAsset(AssetKey::Qris, png);
    press("cart.pay");
    method(1);
    save(window, u"bayar-qris"_s);
    press("pay.finish");
    save(window, u"selesai-qris"_s);
    QTest::qWait(650);
    press("done.new");
    screen->setCart(mockCart(shop));
    press("cart.pay");
    received(150000);
    press("pay.finish");
    save(window, u"selesai-tunai"_s);

    (void)shop.context->settings().setReceipt({u"POS-58"_s, 58, true});
    for (const bool broken : {false, true}) {
        QTest::qWait(650);
        press("done.new");
        shop.printError = broken ? std::optional(Error{ErrorCode::PrintFailed}) : std::nullopt;
        screen->setCart(mockCart(shop));
        press("cart.pay");
        received(150000);
        if (!broken)
            save(window, u"bayar-cetak"_s);
        press("pay.finish");
        QTest::qWait(100);
        save(window, broken ? u"selesai-gagalcetak"_s : u"selesai-tercetak"_s);
    }
}

void credit()
{
    UiShop shop;
    g_shop = &shop;
    sellSome(shop);
    MainWindow window(*shop.context);
    window.enter(shop.cashier());
    present(window, g_options.size);
    auto *screen = window.findChild<CashierScreen *>();
    auto &customers = shop.context->customers();
    const Actor owner{shop.owner().id};
    const auto press = [&](const char *name) { find<Button>(&window, QString::fromLatin1(name))->click(); };
    screen->setCart(mockCart(shop));
    press("cart.pay");
    shootDialog(window, u"kasbon-pilih-kosong"_s, [&] { find<Segmented>(&window, u"pay.method"_s)->button(3)->click(); });
    save(window, u"kasbon-bayar-tanpanama"_s);

    const auto ani = customers.save({0, u"Bu Ani"_s, u"0812-1111-2222"_s}, owner).value();
    (void)customers.save({0, u"Pak Budi"_s}, owner);
    (void)customers.save({0, u"Bapak Haji Muhammad Syamsuddin RT 04 RW2"_s, u"0812-3333-4444"_s}, owner);
    (void)customers.correctDebt(ani, 197'000, u"Kasbon lama"_s, owner);
    shootDialog(window, u"kasbon-pilih"_s, [&] { press("pay.customer"); });
    shootDialog(window, u"kasbon-pilih-tidakada"_s, [&] { press("pay.customer"); },
                [](Dialog *d) { find<QLineEdit>(d, u"customer.search"_s)->setText(u"Pak Joko"_s); });
    whenDialog([&](Dialog *d) {
        shootDialog(window, u"kasbon-pelanggan-baru"_s, [&] { find<Button>(d, u"customer.new"_s)->click(); });
        d->reject();
    });
    press("pay.customer");
    const auto choose = [&](const QString &name) {
        whenDialog([name](Dialog *d) {
            find<QLineEdit>(d, u"customer.search"_s)->setText(name);
            find<Button>(d, u"customer.pick"_s)->click();
        });
        press("pay.customer");
    };
    choose(u"syamsuddin"_s);
    save(window, u"kasbon-bayar-panjang"_s);
    choose(u"ani"_s);
    find<MoneyEdit>(&window, u"pay.down"_s)->setValue(200'000);
    save(window, u"kasbon-bayar-cukup"_s);
    find<MoneyEdit>(&window, u"pay.down"_s)->setValue(25'000);
    save(window, u"kasbon-bayar"_s);
    press("pay.finish");
    save(window, u"kasbon-selesai"_s);
    QTest::qWait(650);
    press("done.new");
    window.go(Page::History);
    save(window, u"kasbon-riwayat"_s);

    window.go(Page::Debts);
    save(window, u"kasbon-layar"_s);
    shootDialog(window, u"kasbon-cicilan"_s, [&] { press("debts.pay"); }, [](Dialog *d) {
        find<MoneyEdit>(d, u"installment.amount"_s)->setValue(900'000);
        find<Button>(d, u"installment.save"_s)->click();
    });
    shootDialog(window, u"kasbon-koreksi"_s, [&] { press("debts.correct"); }, [](Dialog *d) {
        find<MoneyEdit>(d, u"correct.amount"_s)->setValue(100'000);
        find<Button>(d, u"correct.save"_s)->click();
    });
    const auto haji = customers.list(u"syamsuddin"_s).first();
    (void)customers.correctDebt(haji.id, 123'456'789, u"Kasbon lama dari buku catatan yang dipindahkan waktu tokonya mulai memakai aplikasi"_s,
                                {shop.cashier().id, shop.owner().id});
    (void)customers.payInstallment(haji.id, 23'456'789, PayMethod::Transfer, {shop.cashier().id});
    find<QLineEdit>(&window, u"debts.search"_s)->setText(u"syams"_s);
    save(window, u"kasbon-layar-panjang"_s);
    find<QLineEdit>(&window, u"debts.search"_s)->setText(u"entah siapa"_s);
    save(window, u"kasbon-layar-tidakada"_s);
    window.enter(shop.owner());
    window.go(Page::Debts);
    save(window, u"kasbon-layar-pemilik"_s);
}

void returnsScene()
{
    UiShop shop;
    g_shop = &shop;
    const auto day = shop.sampleDay(SampleDay::WithoutReturn);
    auto &context = *shop.context;
    MainWindow window(context);
    window.enter(shop.cashier());
    present(window, g_options.size);
    const auto openSale = [&](qint64 id) {
        window.go(Page::Cashier);
        window.go(Page::History);
        auto *table = find<DataTable>(&window, u"history.table"_s);
        table->select(id);
        emit table->picked(id);
    };
    const auto press = [&](const char *name) { find<Button>(&window, QString::fromLatin1(name))->click(); };
    const auto pick = [](Dialog *d, int reason) { find<QComboBox>(d, u"return.reason"_s)->setCurrentIndex(reason); };
    openSale(day.dus);
    save(window, u"retur-sebelum"_s);
    shootDialog(window, u"retur-kosong"_s, [&] { press("history.return"); });
    shootDialog(window, u"retur-dus"_s, [&] { press("history.return"); }, [&](Dialog *d) {
        find<QtyEdit>(d, u"return.line0"_s)->setText(u"5"_s);
        pick(d, 3);
        find<Button>(d, u"return.confirm"_s)->click();
    });
    openSale(day.credit);
    shootDialog(window, u"retur-kasbon"_s, [&] { press("history.return"); }, [&](Dialog *d) {
        find<Button>(d, u"return.all0"_s)->click();
        pick(d, 0);
    });
    Cart cart = Cart::fresh();
    for (const auto &item : context.catalog().search({}, {})) {
        if (item.stockQty >= 1000)
            cart.lines << CartLine{item.id, item.base().id, 1000};
    }
    const auto coffee = addLongItem(shop, {{0, u"dus isi 40 bungkus"_s, 1000, true, 128'000, {}}}, SellKind::Count);
    cart.lines.prepend(CartLine{coffee, context.catalog().item(coffee)->base().id, 1000});
    const auto total = context.sales().price(cart).total;
    const auto big = context.sales().finalize(cart, {PayMethod::Cash, total}, {total}, {shop.cashier().id}).value();
    openSale(big.saleId);
    shootDialog(window, u"retur-panjang"_s, [&] { press("history.return"); }, [&](Dialog *d) {
        find<Button>(d, u"return.all0"_s)->click();
        pick(d, 1);
    });
    const Actor allowed{shop.cashier().id, shop.owner().id};
    const auto give = [&](qint64 sale, Milli qty) {
        const auto line = context.returns().lines(sale).first().saleLineId;
        (void)context.returns().save({sale, {{line, qty}}, ReturnReason::WrongItem}, allowed);
    };
    give(day.dus, 5000);
    give(day.credit, 5000);
    openSale(day.dus);
    save(window, u"retur-sesudah"_s);
    window.enter(shop.owner());
    openSale(day.credit);
    save(window, u"retur-sesudah-kasbon"_s);
}

void importing()
{
    UiShop shop;
    g_shop = &shop;
    MainWindow window(*shop.context);
    window.enter(shop.owner());
    present(window, g_options.size);
    window.go(Page::Items);
    QTemporaryDir dir;
    const auto path = dir.filePath(u"daftar-harga.csv"_s);
    QFile file(path);
    (void)file.open(QIODevice::WriteOnly);
    file.write("Nama;Harga jual;Barcode;Stok awal;Harga modal;Kemasan;Isi kemasan;Harga kemasan;Nomor rak;Nama pemasok;Tanggal kulakan\n");
    for (int i = 1; i <= 10; ++i)
        file.write("Permen rasa " + QByteArray::number(i) + ";1500;;24;1200;toples;50;70000;;;\n");
    file.write("Mi goreng instan;2600;;;\nMinuman serbuk rasa jeruk dan mangga kemasan ekonomis isi 10 sachet;1000;8,99E+12;;\nKecap;3,5;;;\nSaus;;;;\nBeras ramos;15;;;\nIndomie dus;130000;18990000001280;;\n");
    file.close();
    window.findChild<ItemsScreen *>()->setImportHooks({[path] { return path; }, {}});
    const auto open = [&] { find<Button>(&window, u"items.import"_s)->click(); };
    shootDialog(window, u"impor-awal"_s, open);
    shootDialog(window, u"impor-isi"_s, open, [](Dialog *d) {
        find<Button>(d, u"import.file"_s)->click();
        find<Segmented>(d, u"import.existing"_s)->button(1)->click();
    });
    window.findChild<ItemsScreen *>()->setImportHooks({[] { return QStringLiteral(KS_SOURCE_DIR) + u"/Preparation/contoh-barang.xlsx"_s; }, {}});
    shootDialog(window, u"impor-siap"_s, open, [](Dialog *d) { find<Button>(d, u"import.file"_s)->click(); });
}

// gambar README: satu minggu jualan karangan
void readme()
{
    FakeGoogle google;
    google.account = u"tokoberkah@example.com"_s;
    UiShop shop(UiShop::Fill::Items, false, google.config());
    g_shop = &shop;
    auto &c = *shop.context;
    const Actor owner{shop.owner().id}, rina{shop.cashier().id};
    const std::pair<const char *, QList<Milli>> goods[] = {{"beras", {1000, 2000, 3000, 5000}}, {"telur", {500, 1000, 1500}}, {"minyak", {1000, 2000}}, {"mi", {2000, 3000, 5000}},
                                                          {"gula", {500, 1000}}, {"kopi", {1000, 2000}}, {"gas", {1000}}, {"teh", {1000, 2000}}, {"galon", {1000, 2000}}, {"sabun", {1000}}};
    for (const auto &[key, amounts] : goods) {
        const auto item = shop.item(key);
        (void)c.stock().receive(item.id, item.base().id, 900'000, 900 * item.averageCost, owner);
    }
    QList<qint64> buyers;
    for (const auto &name : {u"Bu Ani"_s, u"Pak Budi"_s, u"Bu Sri"_s, u"Pak Joko"_s})
        buyers << c.customers().save({0, name, u"0812-0000-000%1"_s.arg(buyers.size() + 1)}, owner).value();
    quint32 seed = 7;
    const auto next = [&seed](int below) {
        seed = seed * 1103515245 + 12345;
        return int((seed >> 16) % quint32(below));
    };
    const int busy[] = {41, 43, 54, 55, 39, 42, 30};
    const auto today = shop.clock->t.date();
    for (int day = 0; day < 7; ++day) {
        shop.clock->t = QDateTime(today.addDays(day - 6), {6, 55});
        (void)c.shifts().open(200'000, rina);
        for (int n = 0; n < busy[day]; ++n) {
            shop.clock->t = shop.clock->t.addSecs(300 + next(500));
            Cart cart = Cart::fresh();
            const int first = next(10);
            for (int k = 0; k < 1 + next(3); ++k) {
                const auto &[key, amounts] = goods[(first + k * 3) % 10];
                cart.lines << CartLine{shop.id(key), shop.item(key).base().id, amounts[next(int(amounts.size()))]};
            }
            const auto total = c.sales().price(cart).total;
            const int way = next(20);
            const auto method = way < 13 ? PayMethod::Cash : way < 17 ? PayMethod::Qris : way < 18 ? PayMethod::Transfer : PayMethod::Debt;
            const auto buyer = method == PayMethod::Debt ? std::optional(buyers[next(4)]) : std::nullopt;
            (void)c.sales().finalize(cart, {method, method == PayMethod::Debt ? 0 : total, buyer}, {total}, rina);
        }
        for (const auto buyer : buyers) {
            if (const auto debt = c.customers().customer(buyer)->debt; debt > 60'000 && day < 6)
                (void)c.customers().payInstallment(buyer, debt / 2000 * 1000, PayMethod::Cash, rina);
        }
        (void)c.shifts().addCash(CashKind::Out, 20'000, u"Beli es batu"_s, rina);
        if (day == 6)
            break;
        (void)c.shifts().addCash(CashKind::Out, c.shifts().current()->expected - 200'000, u"Setor ke Bu Siti"_s, rina);
        const auto expected = c.shifts().current()->expected;
        (void)c.shifts().count(expected, rina);
        (void)c.shifts().close(expected, expected, {}, rina);
    }
    MainWindow window(c);
    window.enter(shop.owner());
    present(window, g_options.size);
    window.go(Page::Reports);
    save(window, u"readme-laporan"_s);
    window.go(Page::Debts);
    save(window, u"readme-kasbon"_s);
    window.go(Page::Shift);
    auto *amount = find<MoneyEdit>(&window, u"shift.counted"_s);
    amount->setValue(c.shifts().current()->expected - 1000);
    find<Button>(&window, u"shift.check"_s)->click();
    save(window, u"readme-tutup"_s);

    auto &sheets = c.google();
    sheets.setPace(1);
    sheets.setBrowser([&](const QUrl &url) { return google.browse(url); });
    (void)sheets.setAutomatic(true);
    sheets.signIn();
    if (!QTest::qWaitFor([&] { return !sheets.email().isEmpty(); }, 10'000))
        qFatal("Login contoh macet");
    sheets.sendNow();
    if (!QTest::qWaitFor([&] { return sheets.waiting().isEmpty(); }, 10'000))
        qFatal("Kiriman contoh macet");
    window.go(Page::Settings);
    find<Button>(&window, u"settings.nav.6"_s)->click();
    save(window, u"readme-google"_s);
}

void reports()
{
    UiShop shop;
    g_shop = &shop;
    auto &context = *shop.context;
    MainWindow window(context);
    window.enter(shop.owner());
    present(window, g_options.size);
    window.go(Page::Reports);
    save(window, u"laporan-kosong"_s);
    const auto item = shop.item("beras");
    const auto today = shop.clock->t;
    const Milli kilos[] = {61'000, 68'000, 83'000, 97'000, 58'000, 63'000};
    (void)context.stock().receive(item.id, item.base().id, 900'000, 12'000'000, context.actor());
    for (int i = 0; i < 6; ++i) {
        shop.clock->t = today.addDays(i - 6);
        Cart cart = Cart::fresh();
        cart.lines << CartLine{item.id, item.base().id, kilos[i]};
        const auto total = context.sales().price(cart).total;
        (void)context.sales().finalize(cart, {i % 3 == 0 ? PayMethod::Qris : PayMethod::Cash, total}, {total, true}, {shop.cashier().id});
    }
    shop.clock->t = today;
    shop.sampleDay();
    const auto coffee = addLongItem(shop, {{0, u"dus isi 40 bungkus"_s, 1000, true, 128'000, {}}}, SellKind::Count);
    Cart cart = Cart::fresh();
    cart.lines << CartLine{coffee, context.catalog().item(coffee)->base().id, 2000};
    (void)context.sales().finalize(cart, {PayMethod::Transfer, 256'000}, {256'000}, {shop.cashier().id});
    window.go(Page::Reports);
    save(window, u"laporan"_s);
    auto *chart = find<BarChart>(&window, u"report.chart"_s);
    for (int i = 0; i < 3; ++i)
        QTest::keyClick(chart, Qt::Key_Left);
    save(window, u"laporan-sorot"_s);
    find<Button>(&window, u"report.month30"_s)->click();
    save(window, u"laporan-30hari"_s);
    find<Segmented>(&window, u"report.view"_s)->button(1)->click();
    save(window, u"laporan-tabel"_s);
    shootDialog(window, u"laporan-ekspor"_s, [&] { find<Button>(&window, u"report.export"_s)->click(); });
    shootDialog(window, u"laporan-tanggal"_s, [&] { find<Button>(&window, u"report.pick"_s)->click(); });
    find<Segmented>(&window, u"report.view"_s)->button(0)->click();
    const auto gold = addLongItem(shop, {{0, u"kepingan emas 24 karat"_s, 1000, true, 98'765'400, {}}}, SellKind::Count, u"emas"_s);
    for (const auto method : {PayMethod::Cash, PayMethod::Qris, PayMethod::Transfer}) {
        Cart big = Cart::fresh();
        big.lines << CartLine{gold, context.catalog().item(gold)->base().id, 1000};
        (void)context.sales().finalize(big, {method, 98'765'400}, {98'765'400}, {shop.cashier().id});
    }
    window.go(Page::Reports);
    save(window, u"laporan-besar"_s);
}

void register_()
{
    UiShop shop(UiShop::Fill::Items, false);
    g_shop = &shop;
    auto &context = *shop.context;
    (void)context.settings().setReceipt({u"POS-58"_s, 58, true});
    auto habits = context.settings().cashier();
    habits.askOpening = false;
    (void)context.settings().setCashier(habits);
    MainWindow window(context);
    window.enter(shop.cashier());
    present(window, g_options.size);
    const auto press = [&](const char *name) { find<Button>(&window, QString::fromLatin1(name))->click(); };
    const auto count = [&](Rupiah amount) {
        auto *edit = find<MoneyEdit>(&window, u"shift.counted"_s);
        edit->setValue(amount);
        emit edit->textEdited(edit->text());
        press("shift.check");
    };
    window.go(Page::Shift);
    save(window, u"tutup-belumbuka"_s);
    shootDialog(window, u"tutup-buka"_s, [&] { press("shift.open"); }, [](Dialog *d) { find<Button>(d, u"open.confirm"_s)->click(); });
    shop.sampleDay();
    window.go(Page::Shift);
    save(window, u"tutup-hitung"_s);
    press("shift.check");
    save(window, u"tutup-kosong"_s);
    shootDialog(window, u"tutup-catat"_s, [&] { press("shift.addCash"); }, [](Dialog *d) {
        find<MoneyEdit>(d, u"cash.amount"_s)->setValue(20'000);
        find<Button>(d, u"cash.save"_s)->click();
    });
    (void)context.shifts().addCash(CashKind::Out, 125'000'000, u"Bayar langganan gula pasir dan beras ke Bapak Haji Muhammad Syamsuddin"_s, {shop.owner().id});
    (void)context.shifts().addCash(CashKind::In, 125'000'000, u"Tambah uang receh"_s, {shop.owner().id});
    window.go(Page::Shift);
    count(478'000);
    save(window, u"tutup-kasir"_s);
    window.enter(shop.owner());
    window.go(Page::Shift);
    count(470'000);
    find<QLineEdit>(&window, u"shift.note"_s)->setText(u"Salah kembalian waktu ramai"_s);
    save(window, u"tutup-pemilik"_s);
    press("shift.close");
    save(window, u"tutup-selesai"_s);
    window.go(Page::Shift);
    save(window, u"tutup-sesudah"_s);
}

void history()
{
    UiShop shop;
    g_shop = &shop;
    const auto sell = [&](const QTime &time, std::initializer_list<std::pair<const char *, Milli>> items, PayMethod method, Rupiah discount = 0) {
        shop.clock->t = QDateTime({2026, 12, 23}, time);
        Cart cart = Cart::fresh();
        for (const auto &[key, qty] : items)
            cart.lines << CartLine{shop.id(key), shop.item(key).base().id, qty};
        cart.discount = discount;
        const auto total = shop.context->sales().price(cart).total;
        const auto sold = shop.context->sales().finalize(cart, {method, method == PayMethod::Cash ? (total + 49'999) / 50'000 * 50'000 : 0}, {total},
                                                         {shop.cashier().id});
        return sold.ok() ? sold.value().saleId : 0;
    };
    for (int i = 0; i < 36; ++i)
        sell({8, i}, {{"mi", 1000}}, PayMethod::Cash);
    sell({10, 48}, {{"kerupuk", 2000}, {"susu", 2000}}, PayMethod::Cash);
    sell({11, 2}, {{"gula", 1000}, {"tepung", 1000}}, PayMethod::Cash);
    sell({11, 30}, {{"susu", 6000}, {"biskuit", 1000}}, PayMethod::Qris);
    sell({11, 47}, {{"sabun", 1000}, {"kopi", 1000}}, PayMethod::Cash);
    sell({12, 12}, {{"teh", 3000}, {"kerupuk", 5000}, {"wafer", 2000}}, PayMethod::Cash);
    sell({12, 31}, {{"beras", 10000}, {"minyak", 2000}}, PayMethod::Transfer);
    sell({12, 55}, {{"mi", 10000}, {"kopi", 1000}}, PayMethod::Cash);
    const auto wrong = sell({13, 20}, {{"deterjen", 1000}, {"sabun", 3000}}, PayMethod::Cash);
    shop.clock->t = QDateTime({2026, 12, 23}, {13, 26});
    (void)shop.context->sales().voidSale(wrong, VoidReason::WrongItem, {}, PayMethod::Cash, {shop.cashier().id, shop.owner().id});
    sell({13, 41}, {{"beras", 5000}, {"gula", 2000}}, PayMethod::Cash);
    sell({13, 58}, {{"gas", 1000}, {"galon", 2000}}, PayMethod::Qris);
    sell({14, 7}, {{"beras", 3000}, {"minyak", 2000}, {"mi", 5000}}, PayMethod::Cash, 1500);

    MainWindow window(*shop.context);
    window.enter(shop.cashier());
    present(window, g_options.size);
    window.go(Page::History);
    save(window, u"riwayat"_s);
    find<Segmented>(&window, u"history.paper"_s)->button(1)->click();
    save(window, u"riwayat-80"_s);
    find<QLineEdit>(&window, u"history.search"_s)->setText(u"00"_s);
    auto *table = find<DataTable>(&window, u"history.table"_s);
    table->select(wrong);
    emit table->picked(wrong);
    save(window, u"riwayat-batal"_s);
    find<DataTable>(&window, u"history.table"_s)->select(wrong + 3);
    find<QLineEdit>(&window, u"history.search"_s)->clear();
    shootDialog(window, u"riwayat-batalkan"_s, [&] { find<Button>(&window, u"history.void"_s)->click(); });
    shootDialog(window, u"riwayat-tanggal"_s, [&] { find<Button>(&window, u"history.pick"_s)->click(); });
    window.enter(shop.owner());
    window.go(Page::History);
    find<QLineEdit>(&window, u"history.search"_s)->setText(u"kecap"_s);
    save(window, u"riwayat-tidakada"_s);
}

void items()
{
    UiShop shop;
    g_shop = &shop;
    MainWindow window(*shop.context);
    window.enter(shop.owner());
    present(window, g_options.size);
    window.go(Page::Items);
    auto *form = window.findChild<ItemForm *>();
    save(window, u"barang-awal"_s);
    form->edit(shop.id("mi"));
    find<DataTable>(&window, u"items.table"_s)->select(shop.id("mi"));
    save(window, u"barang"_s);
    const auto press = [&](const char *name) { find<Button>(&window, QString::fromLatin1(name))->click(); };
    shootDialog(window, u"barang-kemasan"_s, [&] { press("form.pack.1"); });
    find<QLineEdit>(&window, u"form.name"_s)->setText(u"Mi goreng jumbo"_s);
    shootDialog(window, u"barang-belumsimpan"_s, [&] { window.go(Page::Cashier); });
    form->edit(shop.id("telur"));
    find<QLineEdit>(&window, u"form.price"_s)->clear();
    press("form.save");
    save(window, u"barang-timbangan"_s);
    form->clear();
    press("items.new");
    save(window, u"barang-baru"_s);
    shootDialog(window, u"barang-kategori"_s, [&] { press("items.categories"); });
    form->clear();
    form->edit(shop.id("minyak"));
    press("items.filter.1");
    save(window, u"barang-menipis"_s);
    form->edit(addLongItem(shop, {{0, u"kg"_s, 1000, true, 15'000, {}}, {0, u"karung 25 kg"_s, 25'000, false, 360'000, {}},
                                  {0, u"karung besar 50 kg"_s, 50'000, false, 999'999'999, {}}}, SellKind::Weight));
    save(window, u"barang-kemasan-panjang"_s);
    form->edit(addLongItem(shop, {{0, u"bungkus besar"_s, 1000, true, 31'000, {}}, {0, u"slop"_s, 10'000, false, 305'000, {}},
                                  {0, u"karton besar"_s, 100'000, false, 13'000'000, {}}}, SellKind::Count, u"anggur"_s));
    save(window, u"barang-satuan-panjang"_s);
}

void stock()
{
    UiShop shop;
    g_shop = &shop;
    sellSome(shop);
    MainWindow window(*shop.context);
    window.enter(shop.owner());
    present(window, g_options.size);
    window.go(Page::Stock);
    auto *screen = window.findChild<StockScreen *>();
    save(window, u"stok-awal"_s);
    const auto edit = [&](const char *name, const QString &text) { find<QLineEdit>(&window, QString::fromLatin1(name))->setText(text); };
    edit("stock.search", u"mi"_s);
    save(window, u"stok-cari"_s);
    screen->scan(shop.item("mi").units[1].barcode);
    edit("stock.qty", u"2"_s);
    edit("stock.cost", u"248.000"_s);
    save(window, u"stok-masuk"_s);
    edit("stock.cost", u"500.000"_s);
    shootDialog(window, u"stok-modal"_s, [&] { find<Button>(&window, u"stock.save"_s)->click(); });
    edit("stock.cost", u"248.000"_s);
    find<Button>(&window, u"stock.save"_s)->click();
    find<Segmented>(&window, u"stock.mode"_s)->button(1)->click();
    screen->scan(shop.item("sabun").base().barcode);
    edit("stock.actual", u"15"_s);
    save(window, u"stok-koreksi"_s);
    find<Button>(&window, u"stock.save"_s)->click();
    find<Segmented>(&window, u"stock.mode"_s)->button(2)->click();
    settle();
    save(window, u"stok-riwayat"_s);
    find<Segmented>(&window, u"stock.mode"_s)->button(0)->click();
    screen->scan(shop.item("wafer").base().barcode);
    edit("stock.qty", u"10"_s);
    edit("stock.cost", u"30.000"_s);
    save(window, u"stok-peringatan"_s);
}

void settingsPages()
{
    UiShop shop;
    g_shop = &shop;
    MainWindow window(*shop.context);
    shop.context->user.reset();
    window.start();
    present(window, g_options.size);
    save(window, u"pembuka"_s);
    window.findChild<Welcome *>()->hide();
    save(window, u"masuk"_s);
    window.enter(shop.owner());
    window.findChild<ReceiptPage *>()->setPrinterList([] { return QStringList{u"POS-58"_s}; });
    (void)shop.context->settings().setReceipt({u"POS-58"_s, 58, true});
    shop.context->scheduler().run();
    shop.context->scheduler().waitIdle();
    window.go(Page::Settings);
    const char *names[] = {"toko", "struk", "kasir", "pengguna", "cadangan", "bahasa", "tentang"};
    for (int i = 0; i < 7; ++i) {
        find<Button>(&window, u"settings.nav.%1"_s.arg(i))->click();
        save(window, u"atur-"_s + QString::fromLatin1(names[i]));
    }

    const auto network = u"\\\\KASIR-DEPAN\\EPSON TM-T82 Receipt (Copy 1) di meja depan"_s;
    window.findChild<ReceiptPage *>()->setPrinterList([=] { return QStringList{network}; });
    (void)shop.context->settings().setReceipt({network, 80, true});
    find<Button>(&window, u"settings.nav.1"_s)->click();
    save(window, u"atur-struk-panjang"_s);
    const QTemporaryDir flash;
    Shop other;
    other.clock.t = other.clock.t.addSecs(90);
    other.addItem(u"Barang toko lain"_s, 1000);
    const Volumes volumes;
    (void)BackupService(other.dir.path(), other.clock, volumes).runDaily({flash.path(), {}, {}});
    (void)shop.context->settings().setBackup({flash.path(), {}, {}});
    shop.context->scheduler().run();
    shop.context->scheduler().waitIdle();
    find<Button>(&window, u"settings.nav.4"_s)->click();
    save(window, u"atur-cadangan-bersama"_s);
}

void googleScene()
{
    FakeGoogle google;
    google.account = u"toko.kelontong.berkah.jaya@example.com"_s;
    google.consent = FakeGoogle::Consent::Nothing;
    UiShop shop(UiShop::Fill::Items, true, google.config());
    g_shop = &shop;
    shop.sampleDay();
    auto &sheets = shop.context->google();
    sheets.setPace(1);
    sheets.setBrowser([&](const QUrl &url) { return google.browse(url); });
    MainWindow window(*shop.context);
    window.enter(shop.owner());
    present(window, g_options.size);
    const auto press = [&](const char *name) { find<Button>(&window, QString::fromLatin1(name))->click(); };
    const auto until = [](const std::function<bool()> &ready) {
        if (!QTest::qWaitFor(ready, 10'000))
            qFatal("Adegan Google macet");
    };
    const auto finished = [&](Dialog *) { until([&] { return !sheets.isSending() && !sheets.isSigningIn(); }); };
    const auto page = [&] {
        window.go(Page::Settings);
        press("settings.nav.6");
    };
    const auto send = [&](const QString &name, const std::function<void(Dialog *)> &prepare = {}) {
        window.go(Page::Reports);
        whenDialog([&, name, prepare](Dialog *formats) {
            whenDialog([&, name, prepare](Dialog *d) {
                if (prepare)
                    prepare(d);
                save(window, name, {d});
                d->reject();
            });
            find<QPushButton>(formats, u"export.google"_s)->click();
        });
        press("report.export");
    };

    page();
    save(window, u"google-belum"_s);
    shootDialog(window, u"google-browser"_s, [&] { press("google.signIn"); });
    google.consent = FakeGoogle::Consent::WithoutPermission;
    shootDialog(window, u"google-izin"_s, [&] { press("google.signIn"); }, finished);
    window.go(Page::Reports);
    shootDialog(window, u"google-ekspor"_s, [&] { press("report.export"); });
    send(u"google-masukdulu"_s);
    google.consent = FakeGoogle::Consent::Allow;
    send(u"google-terkirim"_s, [&](Dialog *d) {
        find<Button>(d, u"dialog.action"_s)->click();
        until([&] { return google.count(u":batchUpdate"_s) > 0 && !sheets.isSending(); });
    });
    google.delayMs = 2000;
    send(u"google-mengirim"_s);
    google.delayMs = 0;
    google.disconnectInternet();
    send(u"google-putus"_s, finished);
    google.connectInternet();
    page();
    save(window, u"google-masuk"_s);
    find<QCheckBox>(&window, u"google.auto"_s)->click();
    save(window, u"google-nyala"_s);
    press("google.now");
    until([&] { return sheets.waiting().isEmpty(); });
    save(window, u"google-bulanan"_s);
    google.revokeEverything();
    press("google.now");
    until([&] { return !sheets.isSignedIn(); });
    save(window, u"google-habis"_s);
}

Receipt longReceipt()
{
    auto r = sampleReceipt();
    r.lines << ReceiptLine{u"Minuman serbuk rasa jeruk isi 10 sachet"_s, u"renceng"_s, 2000, 11500, 23000}
            << ReceiptLine{u"Telur ayam"_s, u"kg"_s, 250, 30000, 7500};
    r.copy = true;
    r.voidedAt = r.at.addSecs(1200);
    return r;
}

void save(const Receipt &receipt, int paper, qreal dots, bool smooth, const QString &name)
{
    const ReceiptPainter painter(receipt, paper);
    QImage image((painter.sizeMm() * dots).toSize(), QImage::Format_RGB32);
    image.fill(Qt::white);
    QPainter p(&image);
    p.setRenderHints(QPainter::Antialiasing | QPainter::TextAntialiasing | QPainter::SmoothPixmapTransform, smooth);
    painter.paint(p, dots);
    p.end();
    image.save(g_options.folder + u'/' + name + u".png"_s);
}

void receipts()
{
    auto withLogo = sampleReceipt();
    QImage logo(260, 160, QImage::Format_ARGB32);
    logo.fill(Qt::transparent);
    QPainter p(&logo);
    p.setRenderHint(QPainter::Antialiasing);
    p.setBrush(QColor(u"#1e6148"_s));
    p.drawRoundedRect(20, 20, 220, 120, 30, 30);
    p.setPen(QColor(u"#fae3a0"_s));
    p.setFont(theme::font(64, 800));
    p.drawText(logo.rect(), Qt::AlignCenter, u"TB"_s);
    p.end();
    QBuffer buffer(&withLogo.logo);
    buffer.open(QIODevice::WriteOnly);
    logo.save(&buffer, "PNG");
    buffer.close();
    for (const int paper : {58, 80}) {
        save(withLogo, paper, 203 / 25.4, false, u"struk-%1"_s.arg(paper));
        save(longReceipt(), paper, 203 / 25.4, false, u"struk-batal-%1"_s.arg(paper));
        save(withLogo, paper, 4.7, true, u"struk-layar-%1"_s.arg(paper));
        (void)saveReceiptPdf(withLogo, paper, g_options.folder + u"/struk-%1.pdf"_s.arg(paper));
    }
}

void print()
{
    for (const int paper : {58, 80}) {
        const auto path = QDir::toNativeSeparators(QFileInfo(g_options.folder).absoluteFilePath() + u"/cetak-%1.pdf"_s.arg(paper));
        const auto error = printOnWindows(ReceiptPainter(longReceipt(), paper), u"Microsoft Print to PDF"_s, path);
        if (error)
            qWarning("%s: %s", qPrintable(path), qPrintable(errorText(*error) + u' ' + error->detail));
    }
}

void startup()
{
    const UiShop open;
    g_shop = &open;
    UiShop shop;
    (void)shop.context->backup().runDaily({});
    QWidget window;
    present(window, g_options.size);
    const auto data = shop.dir.filePath(u"KasirStok.db"_s);
    shop.context.reset();

    QFile::rename(data, data + u".simpan"_s);
    shootDialog(window, u"buka-hilang"_s, [&] { (void)openWithRecovery(shop.dir.path(), &window); });
    QFile::remove(data);
    QFile::rename(data + u".simpan"_s, data);

    QFile file(data);
    if (file.open(QIODevice::ReadWrite)) {
        file.seek(file.size() / 3);
        file.write(QByteArray(int(file.size() / 3), '\x55'));
        file.close();
    }
    shootDialog(window, u"buka-rusak"_s, [&] { (void)openWithRecovery(shop.dir.path(), &window); });
    shootDialog(window, u"buka-gagal-pulih"_s, [&] { closeAfterLostData(&window); });
}

} // namespace

QList<std::pair<QString, std::function<void()>>> scenes()
{
    return {{u"galeri"_s, gallery}, {u"setup"_s, setup}, {u"buka"_s, startup}, {u"login"_s, login}, {u"kasir"_s, cashier}, {u"bayar"_s, payment}, {u"kasbon"_s, credit}, {u"retur"_s, returnsScene}, {u"tutup"_s, register_}, {u"laporan"_s, reports}, {u"impor"_s, importing}, {u"riwayat"_s, history}, {u"barang"_s, items}, {u"stok"_s, stock}, {u"atur"_s, settingsPages}, {u"google"_s, googleScene}, {u"struk"_s, receipts}, {u"cetak"_s, print}, {u"readme"_s, readme}};
}

QStringList sceneNames()
{
    QStringList names;
    for (const auto &[name, scene] : scenes()) {
        if (name != u"cetak"_s && name != u"readme"_s)
            names << name;
    }
    return names;
}

void runScene(const QString &name, const SceneOptions &options)
{
    g_options = options;
    for (const auto &[other, scene] : scenes()) {
        if (other == name)
            scene();
    }
}
