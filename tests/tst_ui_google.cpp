#include "app/export/exportbutton.h"
#include "app/google/googlesheets.h"
#include "app/language.h"
#include "app/settings/googlepage.h"
#include "fakegoogle.h"
#include "till.h"

#include <QCheckBox>
#include <QFile>
#include <QLabel>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

struct Office : FakeGoogle, Till
{
    explicit Office(bool signedIn = true, bool owner = true) : Till(owner, config())
    {
        g().setPace(1);
        g().setBrowser([this](const QUrl &url) { return browse(url); });
        if (signedIn) {
            const TokenStore store(shop.dir.filePath(u"google.dat"_s));
            if (!store.save({signedInAs(account), account, shop.clock->t, shop.google.clientId}).ok())
                qFatal("Login contoh tidak bisa disimpan");
            g().setConfig(shop.google);
        }
    }
    GoogleSheets &g() { return shop.context->google(); }
    void openPage()
    {
        window.go(Page::Settings);
        clickOn(get<Button>("settings.nav.6"));
    }
    void click(const char *name) { clickOn(get<Button>(name)); }
    QString text(const char *name) { return get<QLabel>(name)->text(); }
    bool shows(const char *name) { return get<QWidget>(name)->isVisible(); }
    void exportToGoogle(const std::function<void(Dialog *)> &then)
    {
        whenDialog([then](Dialog *dialog) {
            whenDialog(then);
            clickOn(find<QPushButton>(dialog, u"export.google"_s));
        });
        click("report.export");
    }
    qint64 sell(const char *key)
    {
        auto cart = cartOf(shop.context->catalog(), shop.ids, {{key, 1000}});
        const auto total = shop.context->sales().price(cart).total;
        const auto sold = shop.context->sales().finalize(cart, {PayMethod::Cash, total}, {total}, {shop.cashier().id});
        return sold.ok() ? sold.value().saleId : 0;
    }
};

QString said(Dialog *dialog)
{
    return find<QLabel>(dialog, u"google.text"_s)->text();
}

Button *action(Dialog *dialog)
{
    return find<Button>(dialog, u"dialog.action"_s);
}

void waitFor(Dialog *dialog, const QString &title)
{
    QTRY_COMPARE_WITH_TIMEOUT(dialog->windowTitle(), title, 15'000);
}

} // namespace

class TstUiGoogle : public QObject
{
    Q_OBJECT
private slots:
    void tanpaKunci_tidakAdaMenunya()
    {
        Till till(true);
        till.window.go(Page::Settings);
        QVERIFY(!till.window.findChild<GooglePage *>());
        QVERIFY(!till.window.findChild<Button *>(u"settings.nav.7"_s));
        till.window.go(Page::Reports);
        whenDialog([](Dialog *dialog) {
            QVERIFY(!dialog->findChild<QPushButton *>(u"export.google"_s));
            dialog->reject();
        });
        clickOn(till.get<Button>("report.export"));
    }

    void masukLaluKeluar()
    {
        Office office(false);
        office.openPage();
        QCOMPARE(office.text("google.account"), u"Belum masuk"_s);
        QVERIFY(!office.shows("google.auto") && !office.shows("google.signOut"));
        whenDialog([](Dialog *dialog) {
            QCOMPARE(dialog->windowTitle(), u"Lanjutkan di browser"_s);
            QTRY_VERIFY(!dialog->isVisible());
        });
        office.click("google.signIn");
        QCOMPARE(toastText(&office.window), u"Sudah masuk ke Google."_s);
        QTRY_COMPARE(office.text("google.account"), office.account);
        QVERIFY(office.shows("google.auto") && !office.shows("google.signIn"));
        QVERIFY(office.lastPage.contains("Kembali ke Kasir Stok"));
        QVERIFY(office.lastPage.contains("https://accounts.google.com/Logout"));

        whenDialog([](Dialog *dialog) { clickOn(action(dialog)); });
        office.click("google.signOut");
        QCOMPARE(office.text("google.account"), u"Belum masuk"_s);
        QVERIFY(!QFile::exists(office.shop.dir.filePath(u"google.dat"_s)));
        QTRY_COMPARE(office.count(u"/revoke"_s), 1);
    }

    void halamanPrivasi_sesuaiBahasa()
    {
        LanguageManager language;
        Office office(false);
        office.openPage();
        office.click("google.privacy");
        language.set(u"en"_s);
        office.click("google.privacy");
        const auto docs = u"https://github.com/NathanLABs/Kasir-Stok/blob/main/docs/"_s;
        QCOMPARE(office.opened, (QList{QUrl(docs + u"privasi.md"_s), QUrl(docs + u"privacy.md"_s)}));
    }

    void keluarWaktuInternetPutus_diberiTahuIzinnyaMasihAda()
    {
        Office office;
        office.openPage();
        office.disconnectInternet();
        whenDialog([](Dialog *dialog) { clickOn(action(dialog)); });
        office.click("google.signOut");
        QCOMPARE(office.text("google.account"), u"Belum masuk"_s);
        QTRY_COMPARE(toastText(&office.window), u"Izinnya belum tercabut karena Google tidak bisa dihubungi. Cabut di myaccount.google.com/connections."_s);
    }

    void klikDuaKali_browserTerbukaSekali()
    {
        const HumanClicks clicks;
        Office office(false);
        office.consent = FakeGoogle::Consent::Nothing;
        office.window.go(Page::Reports);
        office.exportToGoogle([&](Dialog *dialog) {
            const auto where = middleOf(action(dialog));
            clickAt(where);
            clickAt(where);
            QTRY_COMPARE(office.opened.size(), 1);
            clicks.wait();
            clickAt(middleOf(action(dialog)));
            QCOMPARE(office.opened.size(), 2);
            clicks.wait();
            clickAt(middleOf(dialog->back()));
        });
        QVERIFY(!office.g().isSigningIn());
    }

    // tombolnya berganti jadi Buka filenya sebelum klik kedua
    void klikDuaKaliCobaLagi_tidakMembukaFilenya()
    {
        const HumanClicks clicks;
        Office office;
        office.window.go(Page::Reports);
        office.disconnectInternet();
        office.exportToGoogle([&](Dialog *dialog) {
            waitFor(dialog, u"Laporannya belum terkirim"_s);
            office.connectInternet();
            clicks.wait();
            const auto where = middleOf(action(dialog));
            QApplication::setDoubleClickInterval(5000);
            clickAt(where);
            waitFor(dialog, u"Laporan terkirim"_s);
            clickAt(where);
            QVERIFY(dialog->isVisible());
            QCOMPARE(office.opened.size(), 0);
            dialog->reject();
        });
    }

    void ditolakDiBrowser_cobaLagi()
    {
        Office office(false);
        office.consent = FakeGoogle::Consent::Deny;
        office.openPage();
        whenDialog([&](Dialog *dialog) {
            waitFor(dialog, u"Belum masuk ke Google"_s);
            QCOMPARE(said(dialog), u"Login Google dibatalkan."_s);
            office.consent = FakeGoogle::Consent::WithoutPermission;
            clickOn(action(dialog));
            waitFor(dialog, u"Belum masuk ke Google"_s);
            QCOMPARE(said(dialog), u"Izin Google Drive-nya belum dicentang. Masuk lagi, lalu centang izinnya."_s);
            office.consent = FakeGoogle::Consent::Allow;
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
            QTRY_VERIFY(!dialog->isVisible());
        });
        office.click("google.signIn");
        QVERIFY(office.g().isSignedIn());
    }

    void bukaLagi_laluKembali()
    {
        Office office(false);
        office.consent = FakeGoogle::Consent::Nothing;
        office.openPage();
        whenDialog([&](Dialog *dialog) {
            QTRY_COMPARE(office.opened.size(), 1);
            clickOn(action(dialog));
            QCOMPARE(office.opened.size(), 2);
            QCOMPARE(office.opened[0], office.opened[1]);
            QVERIFY(office.g().isSigningIn());
            clickOn(dialog->back());
        });
        office.click("google.signIn");
        QVERIFY(!office.g().isSigningIn() && !office.g().isSignedIn());
        QCOMPARE(toastText(&office.window), QString());
        QCOMPARE(office.text("google.account"), u"Belum masuk"_s);
    }

    void ekspor_belumMasuk_loginLaluTerkirim()
    {
        Office office(false);
        office.shop.sampleDay();
        office.window.go(Page::Reports);
        office.exportToGoogle([&](Dialog *dialog) {
            QCOMPARE(dialog->windowTitle(), u"Masuk dengan Google dulu"_s);
            QCOMPARE(office.requests.size(), 0);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
            waitFor(dialog, u"Laporan terkirim"_s);
            QCOMPARE(office.files.size(), 1);
            clickOn(action(dialog));
        });
        QCOMPARE(office.only()->title, u"Laporan 17 sampai 23 Desember 2026, Toko Berkah"_s);
        QCOMPARE(office.only()->sheet(u"Ringkasan"_s)->number(4, 1), 562'000);
        QCOMPARE(office.opened.last().toString(), u"https://docs.google.com/spreadsheets/d/"_s + office.files.firstKey());
    }

    void ekspor_sudahMasuk_langsungTerkirim()
    {
        Office office;
        office.window.go(Page::Reports);
        office.exportToGoogle([&](Dialog *dialog) {
            waitFor(dialog, u"Laporan terkirim"_s);
            QCOMPARE(said(dialog), u"Filenya ada di Google Drive berkah@example.com."_s);
            QCOMPARE(dialog->back()->label(), u"Tutup"_s);
            clickOn(dialog->back());
        });
        QCOMPARE(office.files.size(), 1);
        QVERIFY(office.opened.isEmpty());
    }

    void ekspor_internetPutus_cobaLagi()
    {
        Office office;
        office.window.go(Page::Reports);
        office.disconnectInternet();
        office.exportToGoogle([&](Dialog *dialog) {
            waitFor(dialog, u"Laporannya belum terkirim"_s);
            QCOMPARE(said(dialog), u"Tidak bisa terhubung ke Google. Cek internetnya, lalu coba lagi."_s);
            QCOMPARE(action(dialog)->label(), u"Coba lagi"_s);
            office.connectInternet();
            clickOn(action(dialog));
            waitFor(dialog, u"Laporan terkirim"_s);
            dialog->reject();
        });
        QCOMPARE(office.files.size(), 1);
    }

    void ekspor_loginHabis_masukLagiLaluTerkirim()
    {
        Office office;
        office.window.go(Page::Reports);
        office.revokeEverything();
        office.exportToGoogle([&](Dialog *dialog) {
            waitFor(dialog, u"Laporannya belum terkirim"_s);
            QCOMPARE(action(dialog)->label(), u"Masuk lagi"_s);
            clickOn(action(dialog));
            waitFor(dialog, u"Laporan terkirim"_s);
            dialog->reject();
        });
        QCOMPARE(office.files.size(), 1);
        QVERIFY(office.g().isSignedIn());
    }

    void ekspor_kembaliWaktuMengirim_berhenti()
    {
        Office office;
        office.window.go(Page::Reports);
        office.delayMs = 200;
        office.exportToGoogle([&](Dialog *dialog) {
            QCOMPARE(dialog->windowTitle(), u"Mengirim ke Google Sheets"_s);
            QVERIFY(!action(dialog)->isVisible());
            QTRY_COMPARE(office.count(u"/v4/"_s), 1);
            clickOn(dialog->back());
        });
        QVERIFY(!office.g().isSending());
        QTest::qWait(300);
        QCOMPARE(office.count(u":batchUpdate"_s), 0);
        office.delayMs = 0;
        office.exportToGoogle([&](Dialog *dialog) {
            waitFor(dialog, u"Laporan terkirim"_s);
            dialog->reject();
        });
        QCOMPARE(office.files.size(), 1);
    }

    void enterDuaKali_tidakMembatalkan()
    {
        const HumanClicks clicks;
        Office office(false);
        office.delayMs = 40;
        office.window.go(Page::Reports);
        const auto enterTwice = [] {
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
            QTest::qWait(60);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Return);
        };
        office.exportToGoogle([&](Dialog *dialog) {
            enterTwice();
            waitFor(dialog, u"Laporan terkirim"_s);
            QCOMPARE(office.opened.size(), 1);
            dialog->reject();
        });
        office.disconnectInternet();
        office.exportToGoogle([&](Dialog *dialog) {
            waitFor(dialog, u"Laporannya belum terkirim"_s);
            office.connectInternet();
            enterTwice();
            QVERIFY(dialog->isVisible());
            waitFor(dialog, u"Laporan terkirim"_s);
            QTest::keyClick(QApplication::focusWidget(), Qt::Key_Escape);
        });
        QCOMPARE(office.files.size(), 2);
    }

    void otomatis_statusnyaMengikuti()
    {
        Office office;
        office.openPage();
        auto *automatic = office.get<QCheckBox>("google.auto");
        QVERIFY(!automatic->isChecked() && !office.shows("google.status") && !office.shows("google.now"));
        automatic->click();
        QVERIFY(office.g().automatic());
        QCOMPARE(office.text("google.status"), u"Belum pernah terkirim. Berikutnya waktu Tutup kasir."_s);
        QVERIFY(!office.shows("google.open"));
        office.delayMs = 20;
        office.click("google.now");
        QCOMPARE(office.text("google.status"), u"Sedang mengirim…"_s);
        QVERIFY(!office.get<Button>("google.now")->isEnabled());
        QTRY_COMPARE_WITH_TIMEOUT(office.text("google.status"), u"Terakhir terkirim 23 Desember 2026 pukul 07.00"_s, 10'000);
        office.click("google.open");
        QCOMPARE(office.opened.last().toString(), u"https://docs.google.com/spreadsheets/d/"_s + office.files.firstKey());

        office.disconnectInternet();
        office.click("google.now");
        QTRY_COMPARE_WITH_TIMEOUT(office.text("google.status"), u"Menunggu dikirim: Desember 2026"_s, 10'000);
        QVERIFY(labelSaying(&office.window, u"Tidak bisa terhubung ke Google. Cek internetnya, lalu coba lagi."_s)->isVisible());
        automatic->click();
        QVERIFY(!office.g().automatic() && !office.shows("google.status"));
        office.connectInternet();
        const auto asked = office.requests.size();
        QTest::qWait(100);
        QCOMPARE(office.requests.size(), asked);
        automatic->click();
        QTRY_VERIFY(office.g().waiting().isEmpty());
    }

    void tutupKasir_kasirTidakMelihatApaPun()
    {
        Office office(true, false);
        QVERIFY(office.g().setAutomatic(true).ok());
        QVERIFY(office.sell("beras"));
        office.window.go(Page::Shift);
        typeInto(office.get<MoneyEdit>("shift.counted"), u"215000"_s);
        office.click("shift.check");
        office.click("shift.close");
        QCOMPARE(toastText(&office.window), u"Kasir ditutup. Uangnya pas."_s);
        QCOMPARE(office.g().waiting().size(), 1);
        QTRY_VERIFY_WITH_TIMEOUT(office.g().waiting().isEmpty(), 10'000);
        QCOMPARE(office.only()->sheet(u"Ringkasan"_s)->number(4, 1), 15'000);
        QCOMPARE(toastText(&office.window), u"Kasir ditutup. Uangnya pas."_s);
        QVERIFY(!visibleTexts(&office.window).join(u' ').contains(u"Google"_s));
    }

    void langsungDitutup_laporannyaTetapTerkirim()
    {
        Office office(true, false);
        office.g().setPace(1000);
        office.delayMs = 60;
        QVERIFY(office.g().setAutomatic(true).ok());
        QVERIFY(office.sell("beras"));
        office.window.go(Page::Shift);
        typeInto(office.get<MoneyEdit>("shift.counted"), u"215000"_s);
        office.click("shift.check");
        office.click("shift.close");
        QCOMPARE(office.files.size(), 0);
        QVERIFY(office.window.close());
        QVERIFY(office.g().waiting().isEmpty());
        QCOMPARE(office.only()->sheet(u"Ringkasan"_s)->number(4, 1), 15'000);
    }

    void ditutupWaktuGoogleMacet_tidakLama()
    {
        Office office(true, false);
        QVERIFY(office.g().setAutomatic(true).ok());
        office.g().setPace(50);
        office.delayMs = 60'000;
        office.g().sendNow();
        QElapsedTimer closing;
        closing.start();
        QVERIFY(office.window.close());
        QVERIFY2(closing.elapsed() < 4000, qPrintable(QString::number(closing.elapsed())));
        QCOMPARE(office.g().waiting().size(), 1);
    }

    void loginHabis_hanyaPemilikYangDiberiTahu()
    {
        Office office(true, false);
        QVERIFY(office.g().setAutomatic(true).ok());
        office.revokeEverything();
        office.g().sendNow();
        QTRY_VERIFY(office.g().needsOwner());
        QCOMPARE(toastText(&office.window), QString());
        office.window.lock();
        office.window.enter(office.shop.owner());
        QCOMPARE(toastText(&office.window), u"Laporan belum terkirim ke Google Sheets. Cek di Pengaturan."_s);
        office.openPage();
        QCOMPARE(office.text("google.account"), u"Belum masuk"_s);
        QCOMPARE(office.text("google.status"), u"Menunggu dikirim: Desember 2026"_s);
        QVERIFY(labelSaying(&office.window, u"Login Google-nya sudah tidak berlaku. Masuk lagi."_s)->isVisible());
        whenDialog([](Dialog *dialog) { QTRY_VERIFY(!dialog->isVisible()); });
        office.click("google.signIn");
        QTRY_VERIFY_WITH_TIMEOUT(office.g().waiting().isEmpty(), 10'000);
        QCOMPARE(office.files.size(), 1);
    }

    void satuFileDikunci_disebutBulannya()
    {
        Office office;
        QVERIFY(office.g().setAutomatic(true).ok());
        QVERIFY(office.sell("beras"));
        office.g().sendNow();
        QTRY_VERIFY(office.g().waiting().isEmpty());
        office.only()->locked = true;
        office.openPage();
        office.click("google.now");
        QTRY_VERIFY(!office.g().refused().isEmpty());
        QVERIFY(labelSaying(&office.window, u"Google menolak laporan Desember 2026. Cek sisa ruang Google Drive-mu. Kalau filenya dikunci, buka dulu kuncinya."_s)->isVisible());
    }

    // izinnya sempat dicabut walau aplikasinya langsung ditutup
    void keluarLaluTutup_izinnyaTetapDicabut()
    {
        Office office;
        office.g().setPace(1000);
        office.delayMs = 100;
        office.openPage();
        whenDialog([](Dialog *dialog) { clickOn(action(dialog)); });
        office.click("google.signOut");
        QVERIFY(office.window.close());
        QCOMPARE(office.count(u"/revoke"_s), 1);
        QVERIFY(!office.g().isBusy());
    }

    void terkunciWaktuLogin_dibatalkan()
    {
        Office office(false);
        office.consent = FakeGoogle::Consent::Nothing;
        office.openPage();
        office.window.setIdleLimit(100);
        office.click("google.signIn");
        QTRY_VERIFY(!office.shop.context->user);
        QVERIFY(!office.g().isSigningIn());
        QVERIFY(!QApplication::activeModalWidget());
    }
};

KS_UI_TEST_MAIN(TstUiGoogle)
#include "tst_ui_google.moc"
