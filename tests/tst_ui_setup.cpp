#include "app/images.h"
#include "app/logging.h"
#include "app/mainwindow.h"
#include "app/screens/login.h"
#include "app/screens/setup.h"
#include "app/ui/controls.h"
#include "app/ui/imagepicker.h"
#include "app/ui/pinpad.h"
#include "uisupport.h"

#include <QCheckBox>
#include <QImage>
#include <QSignalSpy>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

void next(QWidget *screen)
{
    clickOn(find<Button>(screen, u"setup.next"_s));
}

// Dari awal sampai layar kode pemulihan.
void fillUntilCode(QWidget *screen)
{
    clickOn(find<Button>(screen, u"setup.language.id"_s));
    clickOn(find<Button>(screen, u"setup.new"_s));
    typeInto(find<QLineEdit>(screen, u"setup.shopName"_s), u"Toko Berkah"_s);
    typeInto(find<QLineEdit>(screen, u"setup.address"_s), u"Jl. Melati No. 8"_s);
    next(screen);
    typeInto(find<QLineEdit>(screen, u"setup.ownerName"_s), u"Bu Siti"_s);
    typeInto(find<QLineEdit>(screen, u"setup.pin"_s), u"1234"_s);
    typeInto(find<QLineEdit>(screen, u"setup.pinAgain"_s), u"1234"_s);
    next(screen);
}

void enterPin(QWidget *screen, const QString &pin)
{
    auto *pad = screen->findChild<PinPad *>();
    pad->setFocus();
    QTest::keyClicks(pad, pin);
    QTest::keyClick(pad, Qt::Key_Return);
}

void pickUser(QWidget *screen, const QString &name)
{
    for (auto *button : screen->findChildren<Button *>()) {
        if (button->objectName().startsWith(u"login.user"_s) && button->label().startsWith(name)) {
            clickOn(button);
            return;
        }
    }
    qFatal("Pengguna %s tidak ada", qPrintable(name));
}

} // namespace

class TstUiSetup : public QObject
{
    Q_OBJECT
private slots:
    void init()
    {
        m_prepared = std::make_unique<QTemporaryDir>();
        qputenv("KASIRSTOK_PREPARATION_DIR", m_prepared->path().toUtf8());
    }

    void tokoBaru_sampaiSelesai()
    {
        UiShop shop(UiShop::Fill::Nothing);
        SetupScreen screen(*shop.context);
        screen.resize(1366, 688);
        screen.show();
        QSignalSpy finished(&screen, &SetupScreen::finished);
        fillUntilCode(&screen);
        const auto code = find<QLabel>(&screen, u"setup.code"_s)->text();
        find<QCheckBox>(&screen, u"setup.codeNoted"_s)->setChecked(true);
        next(&screen);
        typeInto(find<QLineEdit>(&screen, u"setup.cashierName"_s), u"Rina"_s);
        typeInto(find<QLineEdit>(&screen, u"setup.cashierPin"_s), u"5678"_s);
        next(&screen);
        find<Segmented>(&screen, u"setup.paper"_s)->button(1)->click();
        next(&screen);

        QCOMPARE(finished.size(), 1);
        auto &c = *shop.context;
        QCOMPARE(finished.at(0).at(0).value<User>().name, u"Bu Siti"_s);
        QCOMPARE(c.settings().shop().name, u"Toko Berkah"_s);
        QCOMPARE(c.settings().shop().address, u"Jl. Melati No. 8"_s);
        QCOMPARE(c.settings().shop().footer, u"Terima kasih sudah berbelanja"_s);
        QCOMPARE(c.settings().receipt().paperMm, 80);
        QCOMPARE(c.settings().language(), u"id"_s);
        QCOMPARE(c.catalog().categories().size(), 5);
        QCOMPARE(c.catalog().categories().first().name, u"Sembako"_s);
        QCOMPARE(c.auth().users().size(), 2);
        QVERIFY(c.auth().login(c.auth().users().first().id, u"5678"_s).ok());
        QVERIFY(c.auth().verifyOwner(u"1234"_s).ok());
        QVERIFY(c.auth().resetOwnerPin(code, u"9999"_s).ok()); // kode yang ditampilkan memang berlaku
    }

    void kasirPertama_bolehDilewati()
    {
        UiShop shop(UiShop::Fill::Nothing);
        SetupScreen screen(*shop.context);
        screen.show();
        QSignalSpy finished(&screen, &SetupScreen::finished);
        fillUntilCode(&screen);
        find<QCheckBox>(&screen, u"setup.codeNoted"_s)->setChecked(true);
        next(&screen);
        clickOn(find<Button>(&screen, u"setup.skip"_s));
        clickOn(find<Button>(&screen, u"setup.skip"_s));
        QCOMPARE(finished.size(), 1);
        QCOMPARE(shop.context->auth().users().size(), 1);
    }

    // Yang diisi di pengaturan awal harus muat juga di Pengaturan, supaya tidak terpotong waktu disimpan lagi.
    void panjangIsian_samaDenganPengaturan()
    {
        UiShop shop;
        SetupScreen setup(*shop.context);
        MainWindow window(*shop.context);
        window.enter(shop.owner());
        for (const auto &[first, later] : {std::pair{u"setup.shopName"_s, u"shop.name"_s}, std::pair{u"setup.address"_s, u"shop.address"_s},
                                           std::pair{u"setup.phone"_s, u"shop.phone"_s}})
            QCOMPARE(find<QLineEdit>(&setup, first)->maxLength(), find<QLineEdit>(&window, later)->maxLength());
        window.show();
        window.go(Page::Settings);
        clickOn(find<Button>(&window, u"settings.nav.3"_s));
        whenDialog([&](Dialog *dialog) {
            const int longest = find<QLineEdit>(dialog, u"person.name"_s)->maxLength();
            QCOMPARE(find<QLineEdit>(&setup, u"setup.cashierName"_s)->maxLength(), longest);
            QCOMPARE(find<QLineEdit>(&setup, u"setup.ownerName"_s)->maxLength(), longest);
            dialog->reject();
        });
        clickOn(find<Button>(&window, u"people.add"_s));
    }

    void namaTokoDanPin_wajib()
    {
        UiShop shop(UiShop::Fill::Nothing);
        SetupScreen screen(*shop.context);
        screen.show();
        clickOn(find<Button>(&screen, u"setup.language.id"_s));
        clickOn(find<Button>(&screen, u"setup.new"_s));
        next(&screen);
        QVERIFY(visibleTexts(&screen).contains(u"Nama belum diisi."_s));
        typeInto(find<QLineEdit>(&screen, u"setup.shopName"_s), u"Toko"_s);
        next(&screen);
        typeInto(find<QLineEdit>(&screen, u"setup.ownerName"_s), u"Bu Siti"_s);
        typeInto(find<QLineEdit>(&screen, u"setup.pin"_s), u"12"_s);
        next(&screen);
        QVERIFY(visibleTexts(&screen).contains(u"PIN harus 4 sampai 6 angka."_s));
    }

    void pinUlang_harusSama()
    {
        UiShop shop(UiShop::Fill::Nothing);
        SetupScreen screen(*shop.context);
        screen.show();
        clickOn(find<Button>(&screen, u"setup.language.id"_s));
        clickOn(find<Button>(&screen, u"setup.new"_s));
        typeInto(find<QLineEdit>(&screen, u"setup.shopName"_s), u"Toko"_s);
        next(&screen);
        typeInto(find<QLineEdit>(&screen, u"setup.ownerName"_s), u"Bu Siti"_s);
        typeInto(find<QLineEdit>(&screen, u"setup.pin"_s), u"1234"_s);
        typeInto(find<QLineEdit>(&screen, u"setup.pinAgain"_s), u"1235"_s);
        next(&screen);
        QVERIFY(visibleTexts(&screen).contains(u"Kedua PIN belum sama."_s));
        QCOMPARE(find<QLineEdit>(&screen, u"setup.pin"_s)->echoMode(), QLineEdit::Password);
    }

    void kodePemulihan_harusDicatat()
    {
        UiShop shop(UiShop::Fill::Nothing);
        SetupScreen screen(*shop.context);
        screen.show();
        fillUntilCode(&screen);
        auto *button = find<Button>(&screen, u"setup.next"_s);
        QVERIFY(!button->isEnabled());
        find<QCheckBox>(&screen, u"setup.codeNoted"_s)->setChecked(true);
        QVERIFY(button->isEnabled());
    }

    void tutupDiTengah_mulaiLagi()
    {
        UiShop shop(UiShop::Fill::Nothing);
        {
            SetupScreen screen(*shop.context);
            screen.show();
            fillUntilCode(&screen);
            find<QCheckBox>(&screen, u"setup.codeNoted"_s)->setChecked(true);
            next(&screen);
        }
        QVERIFY(!shop.context->auth().hasOwner());
        QCOMPARE(shop.context->settings().shop().name, QString());
        QVERIFY(shop.context->catalog().categories().isEmpty());
    }

    void kembali_isianTidakHilang()
    {
        UiShop shop(UiShop::Fill::Nothing);
        SetupScreen screen(*shop.context);
        screen.show();
        fillUntilCode(&screen);
        const auto code = find<QLabel>(&screen, u"setup.code"_s)->text();
        clickOn(find<Button>(&screen, u"setup.back"_s));
        QCOMPARE(find<QLineEdit>(&screen, u"setup.ownerName"_s)->text(), u"Bu Siti"_s);
        next(&screen);
        QCOMPARE(find<QLabel>(&screen, u"setup.code"_s)->text(), code); // kode yang sudah dicatat tidak berubah
    }

    void gambarDiFolderPreparation_ditawarkan()
    {
        QImage picture(1600, 1200, QImage::Format_RGB32);
        picture.fill(Qt::red);
        QVERIFY(picture.save(m_prepared->filePath(u"qris.png"_s)));
        QFile fake(m_prepared->filePath(u"logo.png"_s));
        QVERIFY(fake.open(QIODevice::WriteOnly));
        fake.write("ini bukan gambar");
        fake.close();

        UiShop shop(UiShop::Fill::Nothing);
        SetupScreen screen(*shop.context);
        screen.show();
        clickOn(find<Button>(&screen, u"setup.language.id"_s));
        clickOn(find<Button>(&screen, u"setup.new"_s));
        QVERIFY(find<ImagePicker>(&screen, u"setup.logo"_s)->image().isEmpty());
        QVERIFY(visibleTexts(&screen).contains(u"Gambar tidak bisa dibaca. Pakai file PNG atau JPG."_s));
        typeInto(find<QLineEdit>(&screen, u"setup.shopName"_s), u"Toko"_s);
        next(&screen);
        typeInto(find<QLineEdit>(&screen, u"setup.ownerName"_s), u"Bu Siti"_s);
        typeInto(find<QLineEdit>(&screen, u"setup.pin"_s), u"1234"_s);
        typeInto(find<QLineEdit>(&screen, u"setup.pinAgain"_s), u"1234"_s);
        next(&screen);
        find<QCheckBox>(&screen, u"setup.codeNoted"_s)->setChecked(true);
        next(&screen);
        clickOn(find<Button>(&screen, u"setup.skip"_s));
        QVERIFY(!find<ImagePicker>(&screen, u"setup.qris"_s)->image().isEmpty());
        next(&screen);

        const auto stored = QImage::fromData(shop.context->settings().asset(AssetKey::Qris), "PNG");
        QCOMPARE(stored.size(), QSize(1000, 750)); // diperkecil, perbandingannya tetap
        QVERIFY(shop.context->settings().asset(AssetKey::Logo).isEmpty());
    }

    void gambar_jpgDanTransparan()
    {
        QTemporaryDir dir;
        QImage photo(300, 200, QImage::Format_RGB32);
        photo.fill(Qt::blue);
        QVERIFY(photo.save(dir.filePath(u"a.jpg"_s)));
        QCOMPARE(QImage::fromData(normalizedPng(dir.filePath(u"a.jpg"_s))).size(), QSize(300, 200));
        QVERIFY(normalizedPng(dir.filePath(u"tidak-ada.png"_s)).isEmpty());
    }

    void pulihkanDariCadangan()
    {
        UiShop source;
        const auto file = source.context->backup().backupTo(source.dir.filePath(u"m"_s)).value();

        UiShop shop(UiShop::Fill::Nothing);
        MainWindow window(*shop.context);
        window.start();
        window.show();
        clickOn(find<Button>(&window, u"setup.language.id"_s));
        clickOn(find<Button>(&window, u"setup.restore"_s));
        auto *setup = window.findChild<SetupScreen *>();
        QVERIFY(!find<Button>(&window, u"setup.next"_s)->isEnabled());
        setup->chooseBackup(source.dir.path());
        QVERIFY(!find<Button>(&window, u"setup.next"_s)->isEnabled()); // folder, bukan file
        setup->chooseBackup(file);
        const auto texts = visibleTexts(&window).join(u'|');
        QVERIFY2(texts.contains(u"23 Desember 2026"_s) && texts.contains(u"24"_s), qPrintable(texts));
        QVERIFY(texts.contains(u"Belum ada transaksi"_s));
        next(&window);

        auto *login = window.findChild<LoginScreen *>();
        QVERIFY(login->isVisible());
        QCOMPARE(shop.context->catalog().search({}, {}).size(), 24);
        pickUser(&window, u"Rina"_s);
        enterPin(&window, u"5678"_s); // PIN dari cadangan
        QCOMPARE(window.current(), Page::Cashier);
        QVERIFY(!login->isVisible());
    }

    void login_salahLaluTerkunci()
    {
        UiShop shop(UiShop::Fill::People);
        LoginScreen screen(*shop.context);
        screen.show();
        screen.refresh();
        QSignalSpy spy(&screen, &LoginScreen::loggedIn);
        auto *pad = screen.findChild<PinPad *>();
        auto *message = find<QLabel>(&screen, u"login.message"_s);
        pickUser(&screen, u"Rina"_s);
        enterPin(&screen, u"0000"_s);
        QCOMPARE(message->text(), u"PIN salah. Sisa 4 percobaan."_s);
        for (int i = 0; i < 4; ++i)
            enterPin(&screen, u"0000"_s);
        QCOMPARE(message->text(), u"Terlalu banyak PIN salah. Coba lagi dalam 30 detik."_s);
        QVERIFY(!pad->isEnabled());
        shop.clock->t = shop.clock->t.addSecs(12);
        QTRY_COMPARE_WITH_TIMEOUT(message->text(), u"Terlalu banyak PIN salah. Coba lagi dalam 18 detik."_s, 3000);
        pickUser(&screen, u"Bu Siti"_s); // pengguna lain tetap bisa masuk
        QVERIFY(pad->isEnabled());
        pickUser(&screen, u"Rina"_s);
        QVERIFY(!pad->isEnabled());
        shop.clock->t = shop.clock->t.addSecs(20);
        QTRY_VERIFY_WITH_TIMEOUT(pad->isEnabled(), 3000);
        QCOMPARE(message->text(), QString());
        enterPin(&screen, u"5678"_s);
        QCOMPARE(spy.size(), 1);
        QCOMPARE(spy.at(0).at(0).value<User>().name, u"Rina"_s);
    }

    // Laptop Full HD dengan skala 150% hanya menyisakan 1280 x 640. Papan PIN tetap utuh, berapa pun penggunanya.
    void login_banyakPengguna_papanPinUtuh_data()
    {
        QTest::addColumn<QSize>("size");
        QTest::addColumn<int>("users");
        for (const auto &size : {QSize(1280, 640), QSize(1366, 688), QSize(1920, 1000)}) {
            for (const int users : {2, 3, 4, 6, 10})
                QTest::addRow("%dx%d, %d orang", size.width(), size.height(), users) << size << users;
        }
    }
    void login_banyakPengguna_papanPinUtuh()
    {
        QFETCH(QSize, size);
        QFETCH(int, users);
        UiShop shop(UiShop::Fill::People);
        const QStringList names{u"Dewi Kartika Anggraini"_s, u"Muhammad Rizky Pratama"_s, u"Siti Nurhaliza Rahmawati"_s, u"Bambang Sutrisno Hadi"_s,
                                u"Agus"_s, u"Yanti Kusumawardani"_s, u"Slamet Riyadi"_s, u"Tono"_s};
        for (int i = 0; i < users - 2; ++i)
            QVERIFY(shop.context->auth().addCashier(names[i], u"1111"_s, {shop.owner().id}).ok());
        LoginScreen screen(*shop.context);
        screen.resize(size);
        screen.show();
        QVERIFY(QTest::qWaitForWindowActive(&screen));
        screen.refresh();
        QCoreApplication::processEvents();

        auto *pad = screen.findChild<PinPad *>();
        const auto box = [&](const QWidget *w) { return QRect(w->mapTo(&screen, QPoint(0, 0)), w->size()); };
        QRect last;
        for (const auto &key : {u"1"_s, u"5"_s, u"9"_s, u"erase"_s, u"0"_s, u"enter"_s}) {
            const auto *button = find<Button>(pad, u"pin."_s + key);
            QCOMPARE(button->size(), QSize(86, 54));
            QVERIFY(!box(button).intersects(last));
            QVERIFY(box(pad).contains(box(button)));
            last = box(button);
        }
        const auto message = box(find<QLabel>(&screen, u"login.message"_s)), forgot = box(find<Button>(&screen, u"login.forgot"_s));
        QVERIFY(box(pad).bottom() < message.top());
        QVERIFY(message.bottom() < forgot.top());
        QVERIFY(forgot.bottom() < size.height());

        // Setiap nama bisa dicapai: langsung terlihat, atau setelah digulir.
        for (const auto &user : shop.context->auth().users()) {
            auto *button = find<Button>(&screen, u"login.user.%1"_s.arg(user.id));
            button->setFocus(Qt::TabFocusReason);
            QTest::keyClick(button, Qt::Key_Space);
            QVERIFY(button->isChecked());
            QCoreApplication::processEvents();
            QCOMPARE(button->visibleRegion().boundingRect(), button->rect());
            QVERIFY(box(button).bottom() < box(pad).top());
        }
    }

    // Setelah pengaturan awal, layar masuk baru pertama kali tampil waktu Pemilik mengunci aplikasinya. Namanya muat dalam
    // dua baris, jadi semuanya terlihat tanpa digulir.
    void login_pertamaKaliTampil_semuaNamaTerlihat()
    {
        for (const auto &size : {QSize(1280, 640), QSize(1366, 688)}) {
            UiShop shop(UiShop::Fill::People);
            QVERIFY(shop.context->auth().addCashier(u"Siti Nurhaliza Rahmawati"_s, u"1111"_s, {shop.owner().id}).ok());
            MainWindow window(*shop.context);
            window.enter(shop.owner());
            window.resize(size);
            window.show();
            QVERIFY(QTest::qWaitForWindowActive(&window));
            window.lock();
            for (const auto &user : shop.context->auth().users())
                QVERIFY2(seenWhole(find<Button>(&window, u"login.user.%1"_s.arg(user.id))), qPrintable(user.name));
        }
    }

    // Selama satu orang terkunci, orang lain tetap bisa dipilih dengan Tab.
    void login_terkunci_namaLainTercapaiKeyboard()
    {
        UiShop shop(UiShop::Fill::People);
        LoginScreen screen(*shop.context);
        screen.show();
        QVERIFY(QTest::qWaitForWindowActive(&screen));
        screen.refresh();
        for (int i = 0; i < 5; ++i)
            enterPin(&screen, u"0000"_s); // Rina, yang pertama
        QVERIFY(!screen.findChild<PinPad *>()->isEnabled());
        QStringList visited;
        for (int i = 0; i < 4; ++i) {
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Tab);
            if (const auto *button = qobject_cast<Button *>(QApplication::focusWidget()))
                visited << button->label();
            QTest::qWait(600); // sisa waktunya diperbarui tiap setengah detik
        }
        QVERIFY2(visited.contains(u"Bu Siti, Pemilik"_s), qPrintable(visited.join(u", "_s)));
    }

    void lupaPin_denganKode()
    {
        UiShop shop(UiShop::Fill::People);
        const auto code = shop.context->auth().renewRecoveryCode(shop.context->actor()).value();
        LoginScreen screen(*shop.context);
        screen.show();
        screen.refresh();
        QString renewed;
        whenDialog([&](Dialog *d) {
            typeInto(find<QLineEdit>(d, u"forgot.code"_s), u"SALAH"_s);
            typeInto(find<QLineEdit>(d, u"forgot.pin"_s), u"4321"_s);
            typeInto(find<QLineEdit>(d, u"forgot.pinAgain"_s), u"4321"_s);
            clickOn(find<Button>(d, u"dialog.action"_s));
            QCOMPARE(d->error(), u"Kode pemulihan salah."_s);
            typeInto(find<QLineEdit>(d, u"forgot.code"_s), code.toLower());
            whenDialog([&](Dialog *shown) {
                renewed = find<QLabel>(shown, u"recovery.code"_s)->text();
                QVERIFY(!find<Button>(shown, u"dialog.action"_s)->isEnabled());
                find<QCheckBox>(shown, u"recovery.noted"_s)->setChecked(true);
                clickOn(find<Button>(shown, u"dialog.action"_s));
            });
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        clickOn(find<Button>(&screen, u"login.forgot"_s));
        QTRY_VERIFY(!renewed.isEmpty());
        QVERIFY(renewed != code);
        QVERIFY(shop.context->auth().verifyOwner(u"4321"_s).ok());
    }

    void gantiPengguna_keranjangTetap()
    {
        UiShop shop;
        MainWindow window(*shop.context);
        window.start();
        window.show();
        pickUser(&window, u"Rina"_s);
        enterPin(&window, u"5678"_s);
        Cart cart = Cart::fresh();
        cart.lines << CartLine{shop.id("mi"), shop.item("mi").base().id, 2000};
        QVERIFY(shop.context->drafts().saveActive(cart).ok());
        clickOn(find<QAbstractButton>(&window, u"rail.user"_s));
        QVERIFY(window.findChild<LoginScreen *>()->isVisible());
        QVERIFY(!shop.context->user);
        pickUser(&window, u"Bu Siti"_s);
        enterPin(&window, u"1234"_s);
        QCOMPARE(shop.context->user->name, u"Bu Siti"_s);
        QCOMPARE(shop.context->drafts().loadActive(), std::optional(cart));
    }

    void pinTidakPernahDitulisKeLog()
    {
        UiShop shop(UiShop::Fill::People);
        {
            const Logging log(shop.dir.path());
            LoginScreen screen(*shop.context);
            screen.show();
            screen.refresh();
            qWarning("mulai");
            enterPin(&screen, u"918273"_s);
            enterPin(&screen, u"5678"_s);
        }
        QFile file(shop.dir.filePath(u"log/kasirstok.log"_s));
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto text = file.readAll();
        QVERIFY(text.contains("mulai"));
        QVERIFY(!text.contains("918273") && !text.contains("5678"));
    }

private:
    std::unique_ptr<QTemporaryDir> m_prepared;
};

KS_UI_TEST_MAIN(TstUiSetup)
#include "tst_ui_setup.moc"
