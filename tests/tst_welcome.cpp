#include "app/mainwindow.h"
#include "app/screens/login.h"
#include "app/ui/enamelpanel.h"
#include "app/ui/welcome.h"
#include "uisupport.h"

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

// Aplikasi yang baru dibuka, belum ada yang masuk.
struct Opened
{
    explicit Opened(UiShop::Fill fill = UiShop::Fill::Items) : shop(fill), window(*shop.context)
    {
        shop.context->user.reset();
        window.resize(1366, 688);
        window.start();
        window.show();
        if (!QTest::qWaitForWindowActive(&window))
            qFatal("Jendela tidak aktif");
    }
    Welcome *welcome() { return window.findChild<Welcome *>(); }
    bool shown() { return welcome() && welcome()->isVisible(); }

    UiShop shop;
    MainWindow window;
};

} // namespace

class TstWelcome : public QObject
{
    Q_OBJECT
private slots:
    void tampilSetiapDibuka_data()
    {
        QTest::addColumn<bool>("newShop");
        QTest::newRow("toko lama") << false;
        QTest::newRow("toko baru") << true;
    }
    void tampilSetiapDibuka()
    {
        QFETCH(bool, newShop);
        Opened app(newShop ? UiShop::Fill::Nothing : UiShop::Fill::Items);
        QVERIFY(app.shown());
        QCOMPARE(app.welcome()->geometry(), app.window.rect()); // menutup seluruh jendela
        const auto texts = visibleTexts(app.welcome());
        QVERIFY(texts.contains(u"Aplikasi ini gratis."_s));
        QVERIFY(texts.contains(u"\u00a9 2026 Nathan William Tjang"_s));
        QVERIFY(texts.contains(u"Aplikasi ini dibuat oleh Nathan William Tjang."_s));
        app.window.resize(1500, 800);
        QCoreApplication::processEvents();
        QCOMPARE(app.welcome()->geometry(), app.window.rect());
    }

    void hilangSendiri()
    {
        Opened app;
        QVERIFY(Welcome::kShowMs >= 2000 && Welcome::kShowMs <= 4000); // sempat dibaca, tidak lama menunggu
        app.welcome()->setDuration(120);
        QTRY_VERIFY(!app.shown());
    }

    void ketikanPertamaTidakHilang()
    {
        Opened app;
        QVERIFY(app.shown());
        for (const auto key : {Qt::Key_5, Qt::Key_6, Qt::Key_7, Qt::Key_8, Qt::Key_Return}) // Rina langsung mengetik PIN
            QTest::keyClick(QApplication::focusWidget(), key);
        QVERIFY(app.shop.context->user.has_value());
        QCOMPARE(app.shop.context->user->name, u"Rina"_s);
        QVERIFY(!app.shown());
    }

    void klik_menutupnya()
    {
        Opened app;
        QTest::mouseClick(app.welcome(), Qt::LeftButton);
        QVERIFY(!app.shown());
    }

    void tidakMunculSaatTerkunci()
    {
        Opened app;
        QTest::mouseClick(app.welcome(), Qt::LeftButton);
        app.window.enter(app.shop.cashier());
        app.window.lock();
        QCoreApplication::processEvents();
        QVERIFY(!app.shown());
        // Di layar masuk keterangannya tetap ada, tanpa menghalangi.
        QVERIFY(app.window.findChild<LoginScreen *>()->findChild<EnamelPanel *>()->accessibleDescription().contains(u"\u00a9 2026 Nathan William Tjang"_s));
    }
};

KS_UI_TEST_MAIN(TstWelcome)
#include "tst_welcome.moc"
