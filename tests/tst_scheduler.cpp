#include "app/backupscheduler.h"
#include "uisupport.h"

#include <QElapsedTimer>
#include <QSignalSpy>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

struct Night
{
    Night() : finished(&scheduler(), &BackupScheduler::finished), notice(&scheduler(), &BackupScheduler::notice) {}
    BackupScheduler &scheduler() { return shop.context->scheduler(); }
    void sell()
    {
        Cart cart = Cart::fresh();
        cart.lines << CartLine{shop.id("mi"), shop.item("mi").base().id, 1000};
        QVERIFY(shop.context->sales().finalize(cart, {PayMethod::Cash, 3500}, {3500}, shop.context->actor()).ok());
    }
    QStringList files()
    {
        QStringList names;
        for (const auto &b : shop.context->backup().daily())
            names << QFileInfo(b.path).fileName();
        return names;
    }
    UiShop shop;
    QSignalSpy finished;
    QSignalSpy notice;
};

} // namespace

class TstScheduler : public QObject
{
    Q_OBJECT
private slots:
    void saatDibuka_sekaliSehari()
    {
        Night night;
        night.scheduler().onStart();
        QTRY_COMPARE(night.finished.size(), 1);
        QCOMPARE(night.files(), QStringList{u"KasirStok_2026-12-23.db"_s});
        QVERIFY(night.shop.context->backup().inspect(night.shop.context->backup().daily().first().path).ok());
        night.scheduler().onStart(); // dibuka lagi di hari yang sama
        QTest::qWait(50);
        QCOMPARE(night.finished.size(), 1);
        QVERIFY(night.notice.isEmpty());
        QVERIFY(!night.scheduler().problem());
    }

    void saatDitutup_kalauAdaPerubahan()
    {
        Night night;
        night.scheduler().onStart();
        QTRY_COMPARE(night.finished.size(), 1);
        night.scheduler().onQuit();
        QCOMPARE(night.finished.size(), 1); // tidak ada yang berubah
        night.sell();
        night.scheduler().onQuit(); // menunggu sampai selesai
        const auto latest = night.shop.context->backup().daily();
        QCOMPARE(latest.size(), 1); // hari yang sama: filenya diganti
        QVERIFY(night.shop.context->backup().inspect(latest.first().path).value().lastSale.has_value());
    }

    void lewatTengahMalam_cadanganBaru()
    {
        Night night;
        night.scheduler().onStart();
        QTRY_COMPARE(night.finished.size(), 1);
        night.scheduler().checkDay();
        QTest::qWait(30);
        QCOMPARE(night.finished.size(), 1);
        night.shop.clock->t = QDateTime({2026, 12, 24}, {0, 1});
        night.scheduler().checkDay();
        QTRY_COMPARE(night.finished.size(), 2);
        QCOMPARE(night.files(), (QStringList{u"KasirStok_2026-12-24.db"_s, u"KasirStok_2026-12-23.db"_s}));
        night.scheduler().checkDay();
        QTest::qWait(30);
        QCOMPARE(night.finished.size(), 2);
    }

    void flashdiskTidakTerpasang_diberitahukan()
    {
        Night night;
        QVERIFY(night.shop.context->settings().setBackup({u"E:/Cadangan"_s, u"0000-0000"_s, u"Cadangan"_s}).ok());
        night.scheduler().run();
        QTRY_COMPARE(night.notice.size(), 1);
        QCOMPARE(night.notice[0][0].value<Error>().code, ErrorCode::BackupTargetMissing);
        QCOMPARE(night.scheduler().problem()->code, ErrorCode::BackupTargetMissing);
        QCOMPARE(night.files().size(), 1); // di komputer ini tetap dibuat
        QVERIFY(night.shop.context->settings().setBackup({}).ok());
        night.scheduler().run();
        QTRY_COMPARE(night.finished.size(), 2);
        QVERIFY(!night.scheduler().problem()); // sudah beres
    }

    void gagal_diberitahukanDanDicobaLagi()
    {
        Night night;
        const auto folder = night.shop.context->backup().folder();
        QDir(folder).removeRecursively();
        QFile blocker(folder); // ada file di tempat foldernya, jadi tidak bisa ditulis
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        night.scheduler().onStart();
        QTRY_COMPARE(night.notice.size(), 1);
        QCOMPARE(night.notice[0][0].value<Error>().code, ErrorCode::BackupFailed);
        QVERIFY(blocker.remove());
        night.scheduler().checkDay();
        QTest::qWait(30);
        QCOMPARE(night.finished.size(), 1); // belum dicoba lagi
        night.shop.clock->t = night.shop.clock->t.addSecs(15 * 60);
        night.scheduler().checkDay();
        QTRY_COMPARE(night.finished.size(), 2);
        QCOMPARE(night.files().size(), 1);
        QVERIFY(!night.scheduler().problem());
    }

    void berjalanDiBelakangLayar()
    {
        Night night;
        QElapsedTimer timer;
        timer.start();
        night.scheduler().run();
        QVERIFY2(timer.elapsed() < 30, qPrintable(QString::number(timer.elapsed())));
        QVERIFY(night.scheduler().isRunning());
        night.sell(); // penjualan tidak menunggu cadangan
        night.scheduler().waitIdle();
        QVERIFY(!night.scheduler().isRunning());
    }
};

KS_UI_TEST_MAIN(TstScheduler)
#include "tst_scheduler.moc"
