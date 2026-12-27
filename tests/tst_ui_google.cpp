#include "app/export/exportbutton.h"
#include "app/google/googlesheets.h"
#include "fakegoogle.h"
#include "till.h"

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
        QTRY_COMPARE(office.files.size(), 1);
        QTest::qWait(300);
        QVERIFY(office.only()->title.startsWith(u"(belum lengkap)"_s));
        QCOMPARE(office.count(u":batchUpdate"_s), 0);
    }
};

KS_UI_TEST_MAIN(TstUiGoogle)
#include "tst_ui_google.moc"
