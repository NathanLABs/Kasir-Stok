#include "app/backupscheduler.h"
#include "app/receipt/receiptview.h"
#include "app/screens/login.h"
#include "app/screens/settingsscreen.h"
#include "app/settings/backuppage.h"
#include "app/settings/receiptpage.h"
#include "app/ui/imagepicker.h"
#include "app/ui/pinpad.h"
#include "app/ui/rail.h"
#include "till.h"

#include <QCheckBox>
#include <QComboBox>
#include <QPlainTextEdit>

#include <atomic>
#include <thread>

#include <windows.h>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

enum Section { Shop, Printing, Selling, People, Backup, Language, About };

// Pemilik di layar Pengaturan.
struct Office : Till
{
    explicit Office(Section section = Shop) : Till(true)
    {
        window.findChild<ReceiptPage *>()->setPrinterList([] { return QStringList{u"POS-58"_s, u"EPSON TM-T82"_s}; });
        window.go(Page::Settings);
        open(section);
    }
    void open(Section section) { clickOn(get<Button>(qPrintable(u"settings.nav.%1"_s.arg(int(section))))); }
    void type(const char *name, const QString &text) { typeInto(get<QLineEdit>(name), text); }
    void click(const char *name) { clickOn(get<Button>(name)); }
    // Lokasi folder disisipi tempat ganti baris yang tidak terlihat.
    bool says(const QString &text) { return visibleTexts(&window).join(u'\n').remove(QChar(0x200b)).contains(text); }
    Settings &settings() { return shop.context->settings(); }
};

void fillPins(Dialog *dialog, const QString &pin, const QString &again)
{
    typeInto(find<PinEdit>(dialog, u"person.pin"_s), pin);
    typeInto(find<PinEdit>(dialog, u"person.pin2"_s), again);
    clickOn(find<Button>(dialog, u"dialog.action"_s));
}

} // namespace

class TstUiSettings : public QObject
{
    Q_OBJECT
private slots:
    // --- toko

    void toko_tampilDiStrukBerikutnya()
    {
        Office office;
        QCOMPARE(office.get<QLineEdit>("shop.name")->text(), u"Toko Berkah"_s);
        office.type("shop.name", u""_s);
        office.click("shop.save");
        QVERIFY(office.says(u"Nama belum diisi."_s));
        office.type("shop.name", u"Toko Rezeki"_s);
        office.type("shop.phone", u"021 555"_s);
        office.type("shop.footer", u"Sampai jumpa"_s);
        office.click("shop.save");
        QCOMPARE(toastText(&office.window), u"Info toko disimpan."_s);
        QCOMPARE(office.window.windowTitle(), u"Kasir Stok, Toko Rezeki"_s);
        office.window.go(Page::Cashier);
        office.add("mi");
        office.shortcut(Qt::Key_F12);
        office.shortcut(Qt::Key_Return);
        const auto receipt = office.shop.context->sales().receipt(office.shop.context->sales().list(u"2026-12-23"_s).first().id);
        QCOMPARE(receipt->shop.name, u"Toko Rezeki"_s);
        QCOMPARE(receipt->shop.phone, u"021 555"_s);
        QCOMPARE(receipt->shop.footer, u"Sampai jumpa"_s);
    }

    void toko_gambarDisimpanDanDihapus()
    {
        Office office;
        QImage picture(80, 40, QImage::Format_RGB32);
        picture.fill(Qt::black);
        const auto path = office.shop.dir.filePath(u"logo.png"_s);
        QVERIFY(picture.save(path));
        QVERIFY(office.get<ImagePicker>("shop.logo")->load(path));
        office.click("shop.save");
        QVERIFY(!office.settings().asset(AssetKey::Logo).isEmpty());
        QVERIFY(office.settings().asset(AssetKey::Qris).isEmpty());
        office.get<ImagePicker>("shop.logo")->setImage({});
        office.click("shop.save");
        QVERIFY(office.settings().asset(AssetKey::Logo).isEmpty());
    }

    // --- struk dan printer

    void cetakContoh()
    {
        Office office(Printing);
        auto *printer = office.get<QComboBox>("receipt.printer");
        QCOMPARE(printer->count(), 3); // belum ada printer, dan dua yang terpasang
        QVERIFY(!office.get<Button>("receipt.sample")->isEnabled());
        printer->setCurrentIndex(printer->findData(u"POS-58"_s));
        clickOn(office.get<Segmented>("receipt.paper")->button(1));
        office.click("receipt.sample");
        QCOMPARE(office.shop.printed.size(), 1);
        QCOMPARE(office.shop.printed[0].shop.name, u"Toko Berkah"_s);
        QCOMPARE(office.shop.printedPaper, QList{80});
        QTRY_COMPARE(toastText(&office.window), u"Struk contoh sudah dicetak."_s);
        office.shop.printError = Error{ErrorCode::PrintFailed};
        office.click("receipt.sample");
        QTRY_COMPARE(toastText(&office.window), u"Struk belum tercetak. Cek kabel dan kertas printer, lalu cetak ulang."_s);
        QVERIFY(office.settings().receipt().printerName.isEmpty()); // mencoba bukan berarti menyimpan

        office.get<QCheckBox>("receipt.auto")->setChecked(false);
        office.click("receipt.save");
        const auto saved = office.settings().receipt();
        QCOMPARE(saved.printerName, u"POS-58"_s);
        QCOMPARE(saved.paperMm, 80);
        QVERIFY(!saved.autoPrint);
    }

    void struk_pratinjauMengikutiPilihan()
    {
        Office office(Printing);
        auto *preview = office.get<ReceiptView>("receipt.preview");
        QVERIFY(preview->accessibleDescription().contains(u"Toko Berkah"_s));
        const int narrow = preview->width();
        clickOn(office.get<Segmented>("receipt.paper")->button(1));
        QVERIFY(preview->width() > narrow);
    }

    // Printer jaringan sering bernama panjang. Namanya disingkat, pratinjau struknya tidak terdorong keluar.
    void printerNamaPanjang_pratinjauTetapTerlihat()
    {
        const auto name = u"\\\\KASIR-DEPAN\\EPSON TM-T82 Receipt (Copy 1) di meja depan"_s;
        Office office;
        office.window.resize(1280, 640);
        office.window.findChild<ReceiptPage *>()->setPrinterList([&] { return QStringList{name}; });
        QVERIFY(office.settings().setReceipt({name, 80, true}).ok());
        office.open(Printing);
        QCOMPARE(seenPercent(office.get<QWidget>("receipt.preview")), 100);
        QCOMPARE(office.get<QComboBox>("receipt.printer")->toolTip(), name);
    }

    void printerHilang_tetapTercantum()
    {
        Office office;
        office.window.go(Page::Cashier);
        QVERIFY(office.settings().setReceipt({u"Printer Lama"_s, 58, true}).ok());
        office.window.go(Page::Settings);
        office.open(Printing);
        QCOMPARE(office.get<QComboBox>("receipt.printer")->currentText(), u"Printer Lama (tidak ditemukan)"_s);
    }

    // --- kasir

    void batasDanPembulatan_langsungBerlaku()
    {
        Office office(Selling);
        const auto priceOf = [&] {
            Cart cart = Cart::fresh();
            cart.lines << CartLine{office.shop.id("telur"), office.shop.item("telur").base().id, 370};
            return office.shop.context->sales().price(cart).total;
        };
        QCOMPARE(priceOf(), 11'100);
        QCOMPARE(office.get<Segmented>("cashier.step")->current(), 1);
        clickOn(office.get<Segmented>("cashier.step")->button(2));
        office.type("cashier.limit", u"0"_s);
        office.get<QCheckBox>("cashier.sound")->setChecked(false);
        office.click("cashier.save");
        QCOMPARE(priceOf(), 11'000);
        QVERIFY(!office.settings().cashier().sound);

        office.window.enter(office.shop.cashier());
        office.add("minyak");
        whenDialog([](Dialog *dialog) {
            find<MoneyEdit>(dialog, u"disc.value"_s)->setValue(500);
            QVERIFY(find<PinEdit>(dialog, u"disc.pin"_s)->isVisible()); // batasnya nol: selalu perlu PIN
            dialog->reject();
        });
        office.shortcut(Qt::Key_F4);
    }

    // --- pengguna

    void pengguna_tambahNonaktifGantiPin()
    {
        Office office(People);
        QVERIFY(office.says(u"Rina"_s) && office.says(u"Bu Siti"_s));
        whenDialog([](Dialog *dialog) {
            clickOn(find<Button>(dialog, u"dialog.action"_s));
            QCOMPARE(dialog->error(), u"Nama belum diisi."_s);
            typeInto(find<QLineEdit>(dialog, u"person.name"_s), u"Dewi"_s);
            fillPins(dialog, u"12"_s, u"12"_s);
            QCOMPARE(dialog->error(), u"PIN harus 4 sampai 6 angka."_s);
            fillPins(dialog, u"2468"_s, u"2469"_s);
            QCOMPARE(dialog->error(), u"Kedua PIN tidak sama."_s);
            fillPins(dialog, u"2468"_s, u"2468"_s);
        });
        office.click("people.add");
        QCOMPARE(toastText(&office.window), u"Dewi bisa masuk mulai sekarang."_s);
        auto &auth = office.shop.context->auth();
        QCOMPARE(auth.users().size(), 3);
        const auto dewi = auth.users()[0]; // kasir urut nama
        QVERIFY(auth.login(dewi.id, u"2468"_s).ok());

        whenDialog([](Dialog *dialog) { fillPins(dialog, u"1357"_s, u"1357"_s); });
        office.click("people.pin.0");
        QVERIFY(auth.login(dewi.id, u"1357"_s).ok());

        office.click("people.active.0");
        QCOMPARE(auth.users().size(), 2);
        QVERIFY(office.says(u"Nonaktif"_s)); // tetap tercantum, bisa diaktifkan lagi
        office.click("people.active.0");
        QCOMPARE(auth.users().size(), 3);
    }

    // Tombol "Aktifkan lagi" muncul persis di tempat tombol "Nonaktifkan".
    void nonaktifkan_klikDuaKali_tetapNonaktif()
    {
        const HumanClicks clicks;
        Office office(People);
        clicks.wait();
        const auto where = middleOf(office.get<Button>("people.active.0"));
        clickAt(where);
        clickAt(where);
        QVERIFY(!office.shop.context->auth().users(true).first().active);
        clicks.wait();
        clickAt(where);
        QVERIFY(office.shop.context->auth().users(true).first().active);
    }

    void pinPemilik_perluPinLama()
    {
        Office office(People);
        whenDialog([](Dialog *dialog) {
            typeInto(find<PinEdit>(dialog, u"person.oldPin"_s), u"0000"_s);
            fillPins(dialog, u"9753"_s, u"9753"_s);
            QCOMPARE(dialog->error(), u"PIN salah. Sisa 4 percobaan."_s);
            typeInto(find<PinEdit>(dialog, u"person.oldPin"_s), u"1234"_s);
            fillPins(dialog, u"9753"_s, u"9753"_s);
        });
        office.click("people.pin.1"); // Rina 0, Bu Siti 1
        QVERIFY(office.shop.context->auth().verifyOwner(u"9753"_s).ok());
        QVERIFY(!office.window.findChild<Button *>(u"people.active.1"_s)); // Pemilik tidak bisa dinonaktifkan
    }

    void kodePemulihanBaru()
    {
        Office office(People);
        QString code;
        whenDialog([&](Dialog *dialog) {
            typeInto(find<PinEdit>(dialog, u"owner.pin"_s), u"1234"_s);
            whenDialog([&](Dialog *next) {
                code = find<QLabel>(next, u"recovery.code"_s)->text();
                auto *done = find<Button>(next, u"dialog.action"_s);
                QVERIFY(!done->isEnabled());
                find<QCheckBox>(next, u"recovery.noted"_s)->setChecked(true);
                clickOn(done);
            });
            clickOn(find<Button>(dialog, u"dialog.action"_s));
        });
        office.click("people.code");
        QTRY_VERIFY(!code.isEmpty());
        QTRY_VERIFY(!QApplication::activeModalWidget());
        QVERIFY(office.shop.context->auth().resetOwnerPin(code, u"4321"_s).ok());
    }

    // --- cadangan

    void cadangkanSekarang_danPilihFolder()
    {
        Office office(Backup);
        QVERIFY(office.says(u"Belum pernah dicadangkan"_s));
        office.click("backup.now");
        QTRY_COMPARE(toastText(&office.window), u"Cadangan selesai dan sudah diperiksa."_s);
        QVERIFY(office.says(u"Terakhir 23 Desember 2026"_s));

        QTemporaryDir other;
        auto *page = office.window.findChild<BackupPage *>();
        page->setFolderChooser([&] { return other.path(); });
        office.click("backup.folder");
        QCOMPARE(QDir::cleanPath(office.settings().backup().extraFolder), QDir::cleanPath(other.path()));
        office.shop.context->scheduler().waitIdle(); // langsung disalin ke folder barunya
        QCoreApplication::processEvents();
        QVERIFY(QFile::exists(other.filePath(u"KasirStok_2026-12-23.db"_s)));
        QVERIFY(office.says(QDir::toNativeSeparators(QDir::cleanPath(other.path()))));

        office.click("backup.copy"); // salinan manual, tidak pernah dihapus aplikasi
        QTRY_VERIFY(toastText(&office.window).startsWith(u"Salinannya disimpan sebagai KasirStok_2026-12-23_"_s));
        QCOMPARE(QDir(other.path()).entryList({u"KasirStok_2026-12-23_*.db"_s}).size(), 1);

        {   // folder itu juga dipakai toko lain
            QFile::remove(other.filePath(u"KasirStok_2026-12-23.db"_s));
            ::Shop another;
            another.clock.t = another.clock.t.addSecs(90);
            another.addItem(u"Barang toko lain"_s, 1000);
            const Volumes none;
            QVERIFY(BackupService(another.dir.path(), another.clock, none).runDaily({other.path(), {}, {}}).ok());
        }
        office.click("backup.now");
        QTRY_VERIFY(office.says(u"Folder itu berisi cadangan lain, jadi toko ini memakai folder sendiri:"_s));
        QVERIFY(office.says(u"KasirStok Toko Berkah"_s));
        QVERIFY(QFile::exists(other.filePath(u"KasirStok Toko Berkah/KasirStok_2026-12-23.db"_s)));
        office.click("backup.noFolder");
        QVERIFY(office.settings().backup().extraFolder.isEmpty());
        page->setFolderChooser([] { return QString(); }); // tidak jadi memilih
        office.click("backup.folder");
        QVERIFY(office.settings().backup().extraFolder.isEmpty());
    }

    // Flashdisknya hilang, dan Pemilik tidak mau memakainya lagi. Peringatannya ikut hilang.
    void janganDipakaiLagi_peringatannyaHilang()
    {
        Office office(Backup);
        const auto missing = u"Flashdisk cadangan tidak terpasang. Cadangan di komputer tetap dibuat."_s;
        QVERIFY(office.settings().setBackup({u"E:/Cadangan"_s, u"0000-0000"_s, u"Cadangan"_s}).ok());
        office.click("backup.now");
        QTRY_VERIFY(labelSaying(office.window.findChild<BackupPage *>(), missing) && office.says(missing));
        office.shop.context->scheduler().waitIdle();
        office.click("backup.noFolder");
        QTRY_VERIFY(!office.shop.context->scheduler().problem()); // tidak dikatakan lagi waktu Pemilik masuk
        QTRY_VERIFY(!labelSaying(office.window.findChild<BackupPage *>(), missing));
    }

    void pulihkan_menjelaskanPinDanTercatat()
    {
        Office office(Backup);
        const auto backup = office.shop.context->backup().backupTo(office.shop.dir.path()); // sebelum sabun dijual
        QVERIFY(backup.ok());
        Cart cart = Cart::fresh();
        cart.lines << CartLine{office.shop.id("sabun"), office.shop.item("sabun").base().id, 2000};
        QVERIFY(office.shop.context->sales().finalize(cart, {PayMethod::Cash, 9000}, {9000}, office.shop.context->actor()).ok());

        office.window.findChild<BackupPage *>()->setFileChooser([&] { return backup.value(); });
        whenDialog([](Dialog *dialog) {
            const auto texts = visibleTexts(dialog).join(u'\n');
            QVERIFY(texts.contains(u"Toko Berkah"_s)); // supaya cadangan toko lain ketahuan
            QVERIFY(texts.contains(u"Dibuat 23 Desember 2026"_s));
            QVERIFY(texts.contains(u"24 barang"_s));
            QVERIFY(texts.contains(u"Belum ada transaksi"_s));
            QVERIFY(texts.contains(u"PIN yang berlaku nanti adalah PIN di cadangan ini."_s));
            typeInto(find<PinEdit>(dialog, u"restore.pin"_s), u"1111"_s);
            clickOn(find<Button>(dialog, u"dialog.action"_s));
            QCOMPARE(dialog->error(), u"PIN salah. Sisa 4 percobaan."_s);
            typeInto(find<PinEdit>(dialog, u"restore.pin"_s), u"1234"_s);
            clickOn(find<Button>(dialog, u"dialog.action"_s));
        });
        office.click("backup.restore");
        QVERIFY(office.window.findChild<LoginScreen *>()->isVisible());
        QCOMPARE(toastText(&office.window), u"Data sudah dipulihkan. Masuk dengan PIN di cadangan itu."_s);
        QCOMPARE(office.shop.item("sabun").stockQty, 22'000);
        Query log(office.shop.context->db(), u"SELECT count(*) FROM audit_log WHERE action = 'restore'"_s);
        QVERIFY(log.next());
        QCOMPARE(log.i32(0), 1);
    }

    // Antivirus memegang file datanya persis waktu pemulihan, jadi datanya tidak bisa diganti maupun dibuka lagi.
    void pulihkanGagalTotal_ditutupDanDatanyaUtuh()
    {
        Office office(Backup);
        auto &shop = office.shop;
        const auto backup = shop.context->backup().backupTo(shop.dir.filePath(u"m"_s)).value();
        const auto path = shop.dir.filePath(u"KasirStok.db"_s);
        std::atomic<HANDLE> held = INVALID_HANDLE_VALUE;
        std::thread antivirus([&] {
            for (int i = 0; i < 20'000 && held == INVALID_HANDLE_VALUE; ++i) {
                held = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ, 0, nullptr, OPEN_EXISTING, 0, nullptr);
                Sleep(1);
            }
        });
        office.window.findChild<BackupPage *>()->setFileChooser([&] { return backup; });
        QStringList texts;
        whenDialog([&](Dialog *dialog) {
            typeInto(find<PinEdit>(dialog, u"restore.pin"_s), u"1234"_s);
            whenDialog([&](Dialog *lost) {
                texts = visibleTexts(lost);
                clickOn(lost->back());
            });
            clickOn(find<Button>(dialog, u"dialog.action"_s));
        });
        office.click("backup.restore");
        antivirus.join();
        QVERIFY(held != INVALID_HANDLE_VALUE);
        QVERIFY(!shop.context->isOpen());
        QTRY_VERIFY(texts.join(u' ').contains(u"Data tokomu tetap ada di komputer ini"_s));
        QTRY_VERIFY(!office.window.isVisible());
        shop.context->scheduler().checkDay(); // tidak ada yang menyentuh layanan yang sudah tertutup
        shop.context->scheduler().onQuit();
        CloseHandle(held);
        auto again = AppContext::open(shop.dir.path(), nullptr, 1000);
        QVERIFY(again.ok());
        QCOMPARE(again.value()->catalog().search({}, {}).size(), 24);
        QVERIFY(again.value()->auth().hasOwner());
    }

    // Bahasa dan keranjang yang tampil mengikuti data yang dipulihkan, bukan data sebelumnya.
    void pulihkan_layarnyaIkutBerganti()
    {
        LanguageManager language;
        Office office(Backup);
        QVERIFY(office.settings().setLanguage(u"en"_s).ok());
        const auto backup = office.shop.context->backup().backupTo(office.shop.dir.filePath(u"m"_s)).value();
        QVERIFY(office.settings().setLanguage(u"id"_s).ok());
        // Keranjang ini gagal tersimpan, jadi hanya ada di layar.
        QVERIFY(Query(office.shop.context->db(), u"CREATE TEMP TRIGGER penuh BEFORE INSERT ON main.drafts BEGIN SELECT RAISE(ABORT, 'penuh'); END"_s).ok());
        office.add("mi");
        QCOMPARE(office.lines().size(), 1);
        office.window.findChild<BackupPage *>()->setFileChooser([&] { return backup; });
        whenDialog([](Dialog *dialog) {
            typeInto(find<PinEdit>(dialog, u"restore.pin"_s), u"1234"_s);
            clickOn(find<Button>(dialog, u"dialog.action"_s));
        });
        office.click("backup.restore");
        QVERIFY(office.window.findChild<LoginScreen *>()->isVisible());
        QCOMPARE(uiLanguage(), u"en"_s);
        QVERIFY(office.says(u"Who is on duty?"_s));
        office.window.enter(office.shop.owner());
        QVERIFY(office.lines().isEmpty());
    }

    void pulihkan_fileRusakDitolak()
    {
        Office office(Backup);
        const auto path = office.shop.dir.filePath(u"foto.db"_s);
        QFile broken(path);
        QVERIFY(broken.open(QIODevice::WriteOnly));
        broken.write("bukan database");
        broken.close();
        office.window.findChild<BackupPage *>()->setFileChooser([&] { return path; });
        office.click("backup.restore");
        QCOMPARE(toastText(&office.window), u"File ini bukan data Kasir Stok."_s);
        QVERIFY(office.shop.context->isOwner());
    }

    void peringatanCadangan_hanyaUntukPemilik()
    {
        Office office;
        QVERIFY(office.settings().setBackup({u"E:/Cadangan"_s, u"0000-0000"_s, u"Cadangan"_s}).ok());
        office.window.enter(office.shop.cashier());
        office.shop.context->scheduler().run();
        office.shop.context->scheduler().waitIdle();
        QCoreApplication::processEvents();
        QVERIFY(toastText(&office.window).isEmpty());
        office.window.enter(office.shop.owner());
        const auto warning = u"Flashdisk cadangan tidak terpasang. Cadangan di komputer tetap dibuat."_s;
        QCOMPARE(toastText(&office.window), warning);
        office.window.go(Page::Settings);
        office.open(Backup);
        QVERIFY(office.says(warning)); // masih bisa dibaca setelah pesannya hilang
    }

    // --- bahasa dan tentang

    void bahasa_langsungBerganti()
    {
        LanguageManager language;
        Office office(Language);
        auto *choice = office.get<Segmented>("language.choice");
        QCOMPARE(choice->current(), 0);
        clickOn(choice->button(1));
        QCOMPARE(uiLanguage(), u"en"_s);
        QCOMPARE(office.settings().language(), u"en"_s);
        QTRY_COMPARE(office.window.findChild<Rail *>()->labels().first(), u"Sell"_s);
        clickOn(choice->button(0));
        QTRY_COMPARE(office.window.findChild<Rail *>()->labels().first(), u"Kasir"_s);
    }

    void tentang_memuatLisensi()
    {
        Office office(About);
        for (const auto &text : {u"Kasir Stok "_s, u"Aplikasi ini gratis."_s, u"\u00a9 2026 Nathan William Tjang"_s,
                                 u"Aplikasi ini dibuat oleh Nathan William Tjang."_s, u"MIT"_s, u"LGPL"_s,
                                 u"https://download.qt.io/official_releases/qt/"_s, QDir::toNativeSeparators(office.shop.context->dataDir())})
            QVERIFY2(office.says(text), qPrintable(text));
        const std::pair<const char *, QString> licenses[] = {{"about.license.0", u"MIT License"_s},
                                                             {"about.license.1", u"GNU LESSER GENERAL PUBLIC LICENSE"_s},
                                                             {"about.license.2", u"GNU GENERAL PUBLIC LICENSE"_s},
                                                             {"about.license.3", u"SIL OPEN FONT LICENSE"_s}};
        for (const auto &[button, start] : licenses) {
            whenDialog([start](Dialog *dialog) {
                QVERIFY2(find<QPlainTextEdit>(dialog, u"license.text"_s)->toPlainText().contains(start, Qt::CaseInsensitive), qPrintable(start));
                dialog->reject();
            });
            office.click(button);
        }
    }

    // Keyboard tidak boleh jatuh ke tombol pertama di bagian yang baru dibuka, misalnya Cadangkan sekarang.
    void pindahBagian_enterTidakMenekanApaPun()
    {
        Office office;
        office.get<QLineEdit>("shop.name")->setFocus();
        for (int i = About; i >= 0; --i) {
            auto *nav = office.get<Button>(qPrintable(u"settings.nav.%1"_s.arg(i)));
            clickAt(middleOf(nav));
            QCOMPARE(QApplication::focusWidget(), nav);
        }
    }

    void isianBelumDisimpan_ditanya()
    {
        Office office;
        office.type("shop.name", u"Toko Lain"_s);
        whenDialog([](Dialog *dialog) { clickOn(dialog->back()); });
        office.open(Backup);
        QVERIFY(office.get<QLineEdit>("shop.name")->isVisible());
        QVERIFY(office.get<Button>("settings.nav.0")->isChecked());
        whenDialog([](Dialog *dialog) { clickOn(find<Button>(dialog, u"dialog.action"_s)); });
        office.window.go(Page::Cashier);
        QCOMPARE(office.settings().shop().name, u"Toko Lain"_s);
        QCOMPARE(office.window.current(), Page::Cashier);
    }

    // --- kunci otomatis

    void pemilikDiam_terkunci()
    {
        Office office;
        QCOMPARE(office.window.idleLimit(), 10 * 60 * 1000);
        office.window.setIdleLimit(150);
        office.window.go(Page::Cashier);
        office.add("mi");
        for (int i = 0; i < 4; ++i) { // masih dipakai: tidak terkunci
            QTest::qWait(80);
            QTest::keyClick(office.search, Qt::Key_Left);
        }
        QVERIFY(office.shop.context->isOwner());
        QTRY_VERIFY(!office.shop.context->user);
        QVERIFY(office.window.findChild<LoginScreen *>()->isVisible());
        office.window.enter(office.shop.owner());
        QCOMPARE(office.lines().size(), 1); // keranjangnya tetap ada
    }

    void pemilikDiam_dialognyaIkutTertutup()
    {
        Office office;
        office.window.go(Page::Cashier);
        office.window.setIdleLimit(100);
        office.add("mi");
        office.shortcut(Qt::Key_F6); // dialog ini ditinggal terbuka; kembali setelah terkunci
        QTRY_VERIFY(!office.shop.context->user);
        QCOMPARE(office.lines().size(), 1); // tidak jadi ditahan
    }

    // Sepuluh menit melayani pembeli tidak membuang barang yang sedang diketik.
    void pemilikDiam_isiannyaTetapAda()
    {
        Office office;
        auto *login = office.window.findChild<LoginScreen *>();
        const auto wait = [&] {
            office.window.setIdleLimit(60);
            QTRY_VERIFY(!office.shop.context->user);
            QVERIFY(login->isVisible());
            office.window.setIdleLimit(600'000);
        };
        office.window.go(Page::Items);
        office.click("items.new");
        typeInto(office.get<QLineEdit>("form.name"), u"Kecap manis"_s);
        wait();
        office.window.enter(office.shop.owner());
        QCOMPARE(office.window.current(), Page::Items);
        QCOMPARE(office.get<QLineEdit>("form.name")->text(), u"Kecap manis"_s);
        QVERIFY(office.get<QLineEdit>("form.name")->isVisible());
        QVERIFY(office.get<QLineEdit>("form.name")->hasFocus());
        QVERIFY(office.get<QAbstractButton>(qPrintable(u"rail.%1"_s.arg(int(Page::Items))))->isChecked());
        QCOMPARE(toastText(&office.window), u"Isian yang belum disimpan masih ada."_s);

        wait();
        office.window.enter(office.shop.cashier()); // orang lain: mulai dari Kasir
        QCOMPARE(office.window.current(), Page::Cashier);
        office.window.enter(office.shop.owner());
        QCOMPARE(office.window.current(), Page::Cashier);

        office.window.go(Page::Stock); // tanpa isian apa pun, seperti biasa
        wait();
        office.window.enter(office.shop.owner());
        QCOMPARE(office.window.current(), Page::Cashier);
    }

    // Windows sedang dimatikan: pertanyaan tidak akan terlihat, dan hanya menahan komputernya.
    void windowsDimatikan_tidakBertanya()
    {
        Office office;
        office.window.go(Page::Items);
        office.click("items.new");
        typeInto(office.get<QLineEdit>("form.name"), u"Kecap manis"_s);
        whenDialog([](Dialog *dialog) { clickOn(dialog->back()); });
        QVERIFY(!office.window.close()); // ditutup biasa: ditanya
        QVERIFY(QMetaObject::invokeMethod(qApp, "aboutToQuit", Qt::DirectConnection));
        bool asked = false;
        QTimer::singleShot(100, qApp, [&] {
            if (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
                asked = true;
                dialog->reject();
            }
        });
        QVERIFY(office.window.close());
        QTest::qWait(150);
        QVERIFY(!asked);
    }

    void kasirDiam_tidakTerkunci()
    {
        Office office;
        office.window.setIdleLimit(60);
        office.window.enter(office.shop.cashier());
        QTest::qWait(200);
        QVERIFY(office.shop.context->user);
    }
};

KS_UI_TEST_MAIN(TstUiSettings)
#include "tst_ui_settings.moc"
