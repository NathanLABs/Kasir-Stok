#include "app/dialogs/confirm.h"
#include "app/logging.h"
#include "app/mainwindow.h"
#include "app/singleinstance.h"
#include "app/startup.h"
#include "app/ui/controls.h"
#include "app/ui/pinpad.h"
#include "app/ui/rail.h"
#include "app/ui/theme.h"
#include "app/ui/toast.h"
#include "uisupport.h"

#include <QClipboard>
#include <QComboBox>
#include <QMenu>
#include <QPlainTextEdit>
#include <QProcess>
#include <QSignalSpy>
#include <QThread>

#include <windows.h>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

qreal contrast(const QColor &a, const QColor &b)
{
    const auto luminance = [](const QColor &c) {
        const auto channel = [](qreal v) { return v <= 0.03928 ? v / 12.92 : std::pow((v + 0.055) / 1.055, 2.4); };
        return 0.2126 * channel(c.redF()) + 0.7152 * channel(c.greenF()) + 0.0722 * channel(c.blueF());
    };
    const qreal x = luminance(a), y = luminance(b);
    return (qMax(x, y) + 0.05) / (qMin(x, y) + 0.05);
}

} // namespace

class TstUiShell : public QObject
{
    Q_OBJECT
private slots:
    void warna_cukupKontras()
    {
        const auto pairs = theme::pairs();
        QVERIFY(pairs.size() >= 15);
        for (const auto &pair : pairs) {
            const auto ratio = contrast(pair.front, pair.back);
            QVERIFY2(ratio >= pair.minimum, qPrintable(u"%1: %2"_s.arg(pair.where).arg(ratio)));
        }
        for (int i = 0; i < 8; ++i)
            QVERIFY(contrast(theme::color(theme::Token::Ink), theme::categoryColor(i)) >= 4.5);
    }

    void contohIsian_cukupKontras()
    {
        for (const bool bare : {false, true}) {
            QLineEdit edit;
            edit.setProperty("bare", bare);
            edit.setPlaceholderText(u"Contoh"_s);
            edit.show();
            const auto shown = edit.palette().color(QPalette::PlaceholderText);
            QCOMPARE(shown.alpha(), 255); // bukan setengah transparan
            QVERIFY(contrast(shown, theme::color(theme::Token::White)) >= 4.5);
        }
    }

    void dialog_tinggiMenurutIsinya()
    {
        QWidget window;
        window.resize(900, 700);
        window.show();
        Dialog dialog(&window, u"Judul"_s);
        dialog.addText(u"Satu kalimat pendek."_s);
        dialog.addAction(u"Simpan"_s);
        dialog.show();
        const int before = dialog.height();
        QVERIFY2(before <= dialog.layout()->totalHeightForWidth(dialog.width()), qPrintable(QString::number(before)));
        dialog.setError(u"Kesalahan yang cukup panjang supaya memakan dua baris di dalam dialog ini, jadi dialognya bertambah tinggi."_s);
        QTRY_VERIFY(dialog.height() > before + 20);
        dialog.setError({});
        QTRY_COMPARE(dialog.height(), before);
    }

    void huruf_terpasang()
    {
        QCOMPARE(QApplication::font().family(), u"Plus Jakarta Sans"_s);
        // Tiap ketebalan benar-benar berbeda, bukan huruf biasa yang ditebalkan.
        const QList<std::pair<int, QString>> faces{
            {400, u"Regular"_s}, {500, u"Medium"_s}, {600, u"SemiBold"_s}, {700, u"Bold"_s}, {800, u"ExtraBold"_s}};
        for (const auto &[weight, style] : faces) {
            const QFontInfo info(theme::font(40, weight));
            QCOMPARE(info.family(), u"Plus Jakarta Sans"_s);
            QCOMPARE(info.styleName(), style);
        }
    }

    void menu_sesuaiPeran()
    {
        UiShop shop;
        MainWindow window(*shop.context);
        window.enter(shop.cashier());
        auto *rail = window.findChild<Rail *>();
        QCOMPARE(rail->labels(), (QStringList{u"Kasir"_s, u"Riwayat"_s, u"Kasbon"_s}));
        QCOMPARE(window.current(), Page::Cashier);
        window.enter(shop.owner());
        QCOMPARE(rail->labels(), (QStringList{u"Kasir"_s, u"Riwayat"_s, u"Kasbon"_s, u"Barang"_s, u"Stok"_s, u"Pengaturan"_s}));
        window.go(Page::Items);
        QCOMPARE(window.current(), Page::Items);
        window.enter(shop.cashier()); // kembali ke layar yang boleh dilihatnya
        QCOMPARE(window.current(), Page::Cashier);
        window.go(Page::Settings); // kasir tidak bisa ke sana lewat jalan lain
        QCOMPARE(window.current(), Page::Cashier);
    }

    void judul_memuatNamaToko()
    {
        UiShop shop;
        MainWindow window(*shop.context);
        window.enter(shop.owner());
        QCOMPARE(window.windowTitle(), u"Kasir Stok, Toko Berkah"_s);
        QVERIFY(window.minimumWidth() <= 1280 && window.minimumHeight() <= 640);
    }

    void moneyEdit_menulisTitikSendiri()
    {
        MoneyEdit edit;
        edit.show();
        QVERIFY(edit.isBlank());
        QTest::keyClicks(&edit, u"150000"_s);
        QCOMPARE(edit.text(), u"150.000"_s);
        QCOMPARE(edit.value(), 150000);
        QTest::keyClicks(&edit, u"x-, "_s);
        QCOMPARE(edit.text(), u"150.000"_s);
        QTest::keyClick(&edit, Qt::Key_Home);
        QTest::keyClicks(&edit, u"2"_s);
        QCOMPARE(edit.text(), u"2.150.000"_s);
        QCOMPARE(edit.cursorPosition(), 1);
        edit.selectAll();
        QApplication::clipboard()->setText(u"Rp 1.250"_s);
        edit.paste();
        QCOMPARE(edit.value(), 1250);
        edit.clear();
        QVERIFY(edit.isBlank());
        QCOMPARE(edit.value(), 0);
        QTest::keyClicks(&edit, u"99999999999999999"_s);
        QCOMPARE(edit.value(), 999'999'999'999);
        edit.setValue(3500);
        QCOMPARE(edit.text(), u"3.500"_s);
    }

    void qtyEdit_titikDanKoma()
    {
        QtyEdit edit;
        edit.setKind(SellKind::Weight);
        for (const auto &text : {u"0.5"_s, u"0,5"_s}) {
            edit.clear();
            QTest::keyClicks(&edit, text);
            QCOMPARE(edit.value(), std::optional<Milli>(500));
        }
        edit.setKind(SellKind::Count);
        QVERIFY(!edit.value());
        edit.setValue(12000);
        QCOMPARE(edit.text(), u"12"_s);
        QCOMPARE(edit.value(), std::optional<Milli>(12000));
    }

    void tombol_menampilkanAmpersand()
    {
        Button button(u"Mbak's & Co"_s);
        QCOMPARE(button.label(), u"Mbak's & Co"_s);
        QVERIFY(button.shortcut().isEmpty()); // "&" tidak berubah menjadi pintasan Alt
        QCOMPARE(button.accessibleName(), u"Mbak's & Co"_s);
        button.setKeyHint(u"F12"_s);
        const int wide = button.sizeHint().width();
        button.setKeyHint({});
        QVERIFY(button.sizeHint().width() < wide);
    }

    void segmented_mouseDanPanah()
    {
        Segmented control;
        control.setOptions({u"Tunai"_s, u"QRIS"_s, u"Transfer"_s});
        control.resize(400, 52);
        control.show();
        QSignalSpy spy(&control, &Segmented::changed);
        QCOMPARE(control.current(), 0);
        clickOn(control.button(2));
        QCOMPARE(control.current(), 2);
        QCOMPARE(spy.takeFirst().at(0).toInt(), 2);
        control.button(2)->setFocus();
        QTest::keyClick(control.button(2), Qt::Key_Left);
        QCOMPARE(control.current(), 1);
        control.setCurrent(0); // dari program: tanpa sinyal
        QCOMPARE(spy.size(), 1);
        clickOn(control.button(0)); // sudah aktif: tidak ada yang berubah
        QCOMPARE(spy.size(), 1);
        QVERIFY(control.button(0)->isChecked());
        QCOMPARE(control.current(), 0);
    }

    void dialog_escDanFokus()
    {
        QWidget window;
        window.resize(800, 600);
        Button opener(u"Buka"_s, &window);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        opener.setFocus();
        Dialog dialog(&window, u"Diskon <b>untuk</b> transaksi ini"_s);
        dialog.addAction(u"Pakai diskon"_s);
        bool seen = false;
        whenDialog([&](Dialog *d) {
            seen = true;
            QCOMPARE(find<Button>(d, u"dialog.back"_s)->label(), u"Kembali"_s);
            QVERIFY(visibleTexts(d).contains(u"Diskon <b>untuk</b> transaksi ini"_s));
            QTest::keyClick(d, Qt::Key_Escape);
        });
        QCOMPARE(dialog.exec(), int(QDialog::Rejected));
        QVERIFY(seen);
        QTRY_VERIFY(opener.hasFocus());
    }

    // Enter menjalankan tombol utama, kecuali yang membuang sesuatu: di sana Enter berarti Kembali.
    void dialog_tombolYangAktif()
    {
        QWidget window;
        window.resize(800, 600);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        for (const auto kind : {Button::Kind::Main, Button::Kind::DangerFill}) {
            Dialog dialog(&window, u"Pulihkan?"_s);
            dialog.addText(u"Tanpa isian apa pun."_s);
            dialog.addChoice(u"Pilihan lain"_s, Button::Kind::Plain);
            auto *action = dialog.addAction(u"Pulihkan"_s, kind);
            bool accepted = false;
            whenDialog([&](Dialog *d) {
                QTRY_COMPARE(QApplication::focusWidget(), kind == Button::Kind::Main ? action : d->back());
                QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
            });
            accepted = dialog.exec() == QDialog::Accepted;
            QCOMPARE(accepted, kind == Button::Kind::Main);
        }
        // Peringatan "Tetap simpan?" tidak boleh terlewat karena Enter yang tertekan dua kali.
        whenDialog([&](Dialog *d) {
            QTRY_COMPARE(QApplication::focusWidget(), d->back());
            d->reject();
        });
        QVERIFY(!confirm(&window, u"Harga di bawah modal"_s, u"Tetap simpan?"_s, u"Tetap simpan"_s));

        Dialog dialog(&window, u"Nama"_s); // isian tetap didahulukan
        auto *edit = new QLineEdit;
        dialog.addWidget(edit);
        dialog.addAction(u"Simpan"_s);
        edit->setFocus();
        whenDialog([&](Dialog *d) {
            QTRY_COMPARE(QApplication::focusWidget(), edit);
            d->reject();
        });
        dialog.exec();
    }

    // Membatalkan transaksi tidak bisa diurungkan. Enter hanya berlaku dari isian yang diketik, misalnya PIN.
    void dialogBerbahaya_enterDiPilihan_tidakMenjalankan()
    {
        QWidget window;
        window.resize(800, 600);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        for (const auto kind : {Button::Kind::Main, Button::Kind::DangerFill}) {
            Dialog dialog(&window, u"Batalkan transaksi?"_s);
            auto *reason = new QComboBox;
            reason->addItems({u"Salah barang"_s, u"Pembeli tidak jadi"_s});
            auto *pin = new PinEdit;
            dialog.addWidget(reason);
            dialog.addWidget(pin);
            dialog.addAction(u"Batalkan transaksi"_s, kind);
            reason->setFocus();
            bool stayed = false;
            whenDialog([&](Dialog *d) {
                QTest::keyClick(reason, Qt::Key_Return);
                stayed = d->isVisible();
                if (stayed) {
                    pin->setFocus();
                    QTest::keyClick(pin, Qt::Key_Return);
                }
            });
            QCOMPARE(dialog.exec(), int(QDialog::Accepted));
            QCOMPARE(stayed, kind == Button::Kind::DangerFill);
        }
    }

    // Banyak orang mengklik dua kali. Klik susulannya hanya berlaku untuk benda yang sama.
    void klikSusulan_bendaLainDiabaikan()
    {
        const HumanClicks clicks;
        QWidget window;
        window.resize(800, 600);
        Button first(u"Hapus"_s, &window), second(u"Hapus"_s, &window);
        for (auto *button : {&first, &second})
            button->setGeometry(100, 100, 140, 44);
        second.hide();
        int firsts = 0, seconds = 0;
        connect(&first, &QPushButton::clicked, this, [&] {
            ++firsts;
            QThread::msleep(500); // pekerjaannya lama, misalnya memeriksa PIN
            first.hide();
            second.show();
        });
        connect(&second, &QPushButton::clicked, this, [&] { ++seconds; });
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        const auto where = middleOf(&first);
        for (int i = 0; i < 3; ++i)
            clickAt(where);
        QCOMPARE(firsts, 1);
        QCOMPARE(seconds, 0);
        clicks.wait();
        for (int i = 0; i < 3; ++i)
            clickAt(where); // benda yang sama: tiap klik berlaku
        QCOMPARE(seconds, 3);
        second.hide();
        first.show();
        QTest::keyClick(&window, Qt::Key_Shift); // keyboard dipakai di antaranya
        clickAt(where);
        QCOMPARE(firsts, 2);
    }

    // Klik di luar daftar pilihan yang terbuka menutup daftarnya dan sekaligus menekan tombol di sana.
    void klikDiLuarDaftarPilihan_tetapMenekanTombolnya()
    {
        const HumanClicks clicks;
        QWidget window;
        window.resize(800, 600);
        QComboBox combo(&window);
        combo.addItems({u"satu"_s, u"dua"_s});
        combo.setGeometry(20, 20, 200, 40);
        Button button(u"Simpan"_s, &window);
        button.setGeometry(400, 400, 140, 44);
        int count = 0;
        connect(&button, &QPushButton::clicked, this, [&] { ++count; });
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        clickAt(middleOf(&combo));
        QTRY_VERIFY(QApplication::activePopupWidget());
        const auto where = middleOf(&button);
        QTest::mouseClick(QApplication::activePopupWidget()->windowHandle(), Qt::LeftButton, {},
                          QApplication::activePopupWidget()->mapFromGlobal(where), 10);
        QTRY_VERIFY(!QApplication::activePopupWidget());
        clickAt(where);
        QVERIFY(count >= 1);
    }

    // Setelah tombol diklik, keyboard tetap di tempatnya semula: Enter berikutnya tidak menekan tombol itu lagi.
    void klikTombol_keyboardTidakPindah()
    {
        QWidget window;
        window.resize(800, 600);
        QLineEdit edit(&window);
        Button button(u"Tambah"_s, &window);
        button.move(0, 100);
        Segmented choice(&window);
        choice.setOptions({u"satu"_s, u"dua"_s});
        choice.setGeometry(0, 200, 300, 50);
        window.show();
        QVERIFY(QTest::qWaitForWindowActive(&window));
        edit.setFocus();
        clickAt(middleOf(&button));
        QVERIFY(edit.hasFocus());
        clickAt(middleOf(choice.button(1)));
        QCOMPARE(choice.current(), 1);
        QVERIFY(edit.hasFocus());
        QTest::keyClick(&edit, Qt::Key_Tab); // lewat Tab tetap bisa dicapai
        QVERIFY(button.hasFocus());
        QTest::keyClick(&button, Qt::Key_Tab);
        QVERIFY(choice.button(1)->hasFocus());
    }

    void toast_tampilDanTeksnyaApaAdanya()
    {
        QWidget window;
        window.resize(800, 600);
        window.show();
        QCOMPARE(toastText(&window), QString());
        toast(&window, u"Stok <Kapas> tinggal 3 pcs."_s);
        QCOMPARE(toastText(&window), u"Stok <Kapas> tinggal 3 pcs."_s);
        toast(&window, u"Kedua"_s); // menggantikan yang pertama
        QCOMPARE(toastText(&window), u"Kedua"_s);
    }

    void pinPad_keyboardDanKlik()
    {
        PinPad pad;
        pad.show();
        QSignalSpy spy(&pad, &PinPad::submitted);
        QTest::keyClicks(&pad, u"12x34"_s);
        QTest::keyClick(&pad, Qt::Key_Return);
        QCOMPARE(spy.takeFirst().at(0).toString(), u"1234"_s);
        QCOMPARE(pad.length(), 0); // dikosongkan setelah dikirim
        for (const auto *name : {"pin.5", "pin.6", "pin.7", "pin.8"})
            clickOn(find<Button>(&pad, QString::fromLatin1(name)));
        clickOn(find<Button>(&pad, u"pin.erase"_s));
        clickOn(find<Button>(&pad, u"pin.9"_s));
        clickOn(find<Button>(&pad, u"pin.enter"_s));
        QCOMPARE(spy.takeFirst().at(0).toString(), u"5679"_s);
        QTest::keyClicks(&pad, u"12345678"_s);
        QCOMPARE(pad.length(), 6);
        QTest::keyClick(&pad, Qt::Key_Backspace);
        QCOMPARE(pad.length(), 5);
        pad.clear();
        QTest::keyClicks(&pad, u"123"_s);
        QTest::keyClick(&pad, Qt::Key_Return); // terlalu pendek: belum dikirim
        QVERIFY(spy.isEmpty());
    }

    void dialogTertutup_enterKeduaTidakMenyimpanLagi()
    {
        struct Counter : Dialog
        {
            using Dialog::Dialog;
            void submit() override
            {
                ++saved;
                accept();
            }
            int saved = 0;
        };
        Counter dialog(nullptr, u"Uji"_s);
        auto *edit = new QLineEdit;
        dialog.addWidget(edit);
        auto *action = dialog.addAction(u"Simpan"_s);
        edit->setFocus();
        whenDialog([&](Dialog *) {
            QTest::keyClick(edit, Qt::Key_Return);
            QTest::keyClick(edit, Qt::Key_Return);
            QTest::keyClick(action, Qt::Key_Return);
            action->click();
        });
        dialog.exec();
        QCOMPARE(dialog.saved, 1);
    }

    void gantiBahasa_tanpaBukaUlang()
    {
        UiShop shop;
        LanguageManager language;
        MainWindow window(*shop.context);
        window.enter(shop.cashier());
        auto *rail = window.findChild<Rail *>();
        language.set(u"en"_s);
        QCoreApplication::processEvents();
        QCOMPARE(rail->labels(), (QStringList{u"Sell"_s, u"History"_s, u"Credit"_s}));
        QCOMPARE(uiDate(QDate(2026, 12, 23)), u"23 December 2026"_s);
        QCOMPARE(errorText({ErrorCode::NameRequired}), u"Enter a name."_s);
        language.set(u"id"_s);
        QCoreApplication::processEvents();
        QCOMPARE(rail->labels(), (QStringList{u"Kasir"_s, u"Riwayat"_s, u"Kasbon"_s}));
        QCOMPARE(uiDate(QDate(2026, 12, 23)), u"23 Desember 2026"_s);
    }

    // Menu klik kanan di isian berasal dari Qt, yang tidak punya terjemahan Indonesia.
    void menuKlikKanan_ikutBahasa()
    {
        LanguageManager language;
        const auto menuOf = [](auto &edit) {
            const std::unique_ptr<QMenu> menu(edit.createStandardContextMenu());
            QStringList texts;
            for (const auto *action : menu->actions()) {
                if (!action->isSeparator())
                    texts << action->text().section(u'\t', 0, 0).remove(u'&');
            }
            return texts;
        };
        QLineEdit line;
        QPlainTextEdit text;
        const QStringList indonesian{u"Urungkan"_s, u"Ulangi"_s, u"Potong"_s, u"Salin"_s, u"Tempel"_s, u"Hapus"_s, u"Pilih semua"_s};
        QCOMPARE(menuOf(line), indonesian);
        QCOMPARE(menuOf(text), indonesian);
        language.set(u"en"_s);
        QCOMPARE(menuOf(line).first(), u"Undo"_s);
        language.set(u"id"_s);
        QCOMPARE(menuOf(line), indonesian);
    }

    void bahasaAwal_mengikutiWindows()
    {
        QCOMPARE(LanguageManager::initial(u""_s, QLocale(QLocale::English, QLocale::UnitedStates)), u"en"_s);
        QCOMPARE(LanguageManager::initial(u""_s, QLocale(QLocale::Indonesian, QLocale::Indonesia)), u"id"_s);
        QCOMPARE(LanguageManager::initial(u""_s, QLocale(QLocale::Japanese)), u"id"_s);
        QCOMPARE(LanguageManager::initial(u"en"_s, QLocale(QLocale::Indonesian)), u"en"_s);
    }

    void jendelaKedua_mengaktifkanYangPertama()
    {
        QTemporaryDir dir;
        SingleInstance first(dir.path());
        QVERIFY(first.isFirst());
        QSignalSpy spy(&first, &SingleInstance::activated);
        QProcess second;
        auto environment = QProcessEnvironment::systemEnvironment();
        environment.insert(u"KASIRSTOK_DATA_DIR"_s, dir.path());
        second.setProcessEnvironment(environment);
        second.start(QStringLiteral(KS_APP), {});
        QVERIFY(second.waitForFinished(15000));
        QCOMPARE(second.exitCode(), 0);
        QTRY_COMPARE(spy.size(), 1);
        QVERIFY(!QFile::exists(dir.filePath(u"KasirStok.db"_s))); // yang kedua tidak menyentuh data
    }

    void log_dibatasiUkurannya()
    {
        QTemporaryDir dir;
        {
            Logging log(dir.path(), 2000);
            for (int i = 0; i < 200; ++i)
                qWarning("baris percobaan nomor %d", i);
        }
        const auto files = QDir(dir.filePath(u"log"_s)).entryInfoList(QDir::Files, QDir::Name);
        QCOMPARE(files.size(), 3);
        for (const auto &file : files)
            QVERIFY(file.size() <= 2200);
        QFile newest(dir.filePath(u"log/kasirstok.log"_s));
        QVERIFY(newest.open(QIODevice::ReadOnly));
        QVERIFY(newest.readAll().contains("nomor 199"));
    }

    // Peringatan dari Qt tentang file log yang tertutup tidak boleh masuk lagi ke penulis log dan menunggu dirinya sendiri.
    void log_gagalDibukaLagi_tidakMacet()
    {
        QTemporaryDir dir;
        const Logging log(dir.path(), 500);
        qWarning("pertama");
        const auto path = dir.filePath(u"log/kasirstok.log"_s);
        // Dipegang program lain sehingga tidak bisa diganti nama, dan hanya boleh dibaca.
        const auto held = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(held != INVALID_HANDLE_VALUE);
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner));
        for (int i = 0; i < 50; ++i)
            qWarning("baris percobaan nomor %d", i);
        CloseHandle(held);
        QVERIFY(QFile::setPermissions(path, QFile::ReadOwner | QFile::WriteOwner));
        QVERIFY(QFileInfo(path).size() >= 500);
    }

    void databaseRusak_menawarkanPemulihan()
    {
        UiShop shop;
        QVERIFY(shop.context->backup().runDaily({}).ok());
        const auto folder = shop.dir.path();
        shop.context.reset();
        {
            QFile f(folder + u"/KasirStok.db"_s);
            QVERIFY(f.open(QIODevice::ReadWrite));
            f.seek(f.size() / 3);
            f.write(QByteArray(int(f.size() / 3), '\x55'));
        }
        QStringList texts;
        whenDialog([&](Dialog *d) {
            texts = visibleTexts(d);
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        auto context = openWithRecovery(folder, nullptr);
        QVERIFY(context);
        QCOMPARE(context->catalog().search({}, {}).size(), 24);
        QVERIFY2(texts.join(u' ').contains(u"24 barang"_s), qPrintable(texts.join(u'|')));
    }

    // File datanya terhapus, tetapi cadangannya masih ada: jangan diam-diam dianggap toko baru.
    void dataHilang_menawarkanCadangan()
    {
        UiShop shop;
        QVERIFY(shop.context->backup().runDaily({}).ok());
        const auto folder = shop.dir.path();
        shop.context.reset();
        QVERIFY(QFile::remove(folder + u"/KasirStok.db"_s));
        QStringList texts;
        whenDialog([&](Dialog *d) {
            texts = visibleTexts(d);
            clickOn(find<Button>(d, u"dialog.action"_s));
        });
        auto context = openWithRecovery(folder, nullptr);
        QVERIFY(context);
        QCOMPARE(context->catalog().search({}, {}).size(), 24);
        QVERIFY(context->auth().hasOwner());
        const auto all = texts.join(u' ');
        QVERIFY2(all.contains(u"24 barang"_s) && all.contains(u"tidak ditemukan"_s), qPrintable(all));
    }

    // Pemulihannya gagal, dan file data yang asli masih dipegang antivirus waktu aplikasi dibuka lagi.
    void dataAsliMasihTerkunci_tidakMenjadiTokoKosong()
    {
        UiShop shop;
        const auto folder = shop.dir.path(), data = folder + u"/KasirStok.db"_s, old = data + u".lama"_s;
        shop.context.reset();
        QVERIFY(QFile::rename(data, old));
        const auto held = CreateFileW(reinterpret_cast<LPCWSTR>(old.utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(held != INVALID_HANDLE_VALUE);
        const auto first = AppContext::open(folder, nullptr, 1000);
        QVERIFY(!first.ok());
        QCOMPARE(first.error().code, ErrorCode::DatabaseUnavailable); // ada tombol Coba lagi
        QVERIFY(!QFile::exists(data));
        CloseHandle(held);
        auto second = AppContext::open(folder, nullptr, 1000);
        QVERIFY(second.ok());
        QVERIFY(second.value()->auth().hasOwner());
        QCOMPARE(second.value()->catalog().search({}, {}).size(), 24);
        QVERIFY(!QFile::exists(old));
    }

    void dataHilang_tokoBaru_cadanganLamaDisisihkan()
    {
        UiShop shop;
        QVERIFY(shop.context->backup().runDaily({}).ok());
        const auto folder = shop.dir.path();
        shop.context.reset();
        QVERIFY(QFile::remove(folder + u"/KasirStok.db"_s));
        whenDialog([&](Dialog *d) { clickOn(find<Button>(d, u"startup.new"_s)); });
        auto context = openWithRecovery(folder, nullptr);
        QVERIFY(context);
        QVERIFY(!context->auth().hasOwner());
        QVERIFY(context->backup().daily().isEmpty()); // toko baru tidak menimpa atau menggeser yang lama
        const auto kept = QDir(folder + u"/cadangan"_s).entryList({u"toko-lama_*.db"_s});
        QCOMPARE(kept.size(), 1);
        QCOMPARE(context->backup().inspect(folder + u"/cadangan/"_s + kept.first()).value().itemCount, 24);
        context.reset();
        context = openWithRecovery(folder, nullptr); // tidak ditanya lagi
        QVERIFY(context);
    }

    void dataHilang_ditutupSaja()
    {
        UiShop shop;
        QVERIFY(shop.context->backup().runDaily({}).ok());
        const auto folder = shop.dir.path();
        shop.context.reset();
        QVERIFY(QFile::remove(folder + u"/KasirStok.db"_s));
        whenDialog([&](Dialog *d) { clickOn(d->back()); });
        QVERIFY(!openWithRecovery(folder, nullptr));
        QCOMPARE(QDir(folder + u"/cadangan"_s).entryList({u"KasirStok_*.db"_s}).size(), 1);
    }
};

KS_UI_TEST_MAIN(TstUiShell)
#include "tst_ui_shell.moc"
