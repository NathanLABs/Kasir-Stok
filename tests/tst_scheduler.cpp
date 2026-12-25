#include "app/backupscheduler.h"
#include "app/mainwindow.h"
#include "app/singleinstance.h"
#include "app/startup.h"
#include "uisupport.h"

#include <QElapsedTimer>
#include <QSignalSpy>

#include <atomic>
#include <thread>

#include <windows.h>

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

    // Waktu Windows dimatikan, Qt memanggil aboutToQuit selagi menangani WM_ENDSESSION, lalu prosesnya dihentikan.
    // Kode setelah exec() tidak pernah berjalan.
    void windowsDimatikan_cadanganTerakhirTetapDibuat()
    {
        Night night;
        SingleInstance instance(night.shop.dir.path());
        QVERIFY(instance.isFirst());
        QWidget window;
        backupWhenQuitting(*night.shop.context, instance, window);
        night.scheduler().onStart();
        QTRY_COMPARE(night.finished.size(), 1);
        night.sell();
        QVERIFY(QMetaObject::invokeMethod(qApp, "aboutToQuit", Qt::DirectConnection));
        auto &backup = night.shop.context->backup();
        QVERIFY(backup.inspect(backup.daily().first().path).value().lastSale);
        QVERIFY(SingleInstance(night.shop.dir.path()).isFirst()); // aplikasinya sudah boleh dibuka lagi
        QVERIFY(QMetaObject::invokeMethod(qApp, "aboutToQuit", Qt::DirectConnection)); // ditutup biasa sesudahnya
        QCOMPARE(night.finished.size(), 2);
    }

    // Cadangan hari ini dibuat sebelum pemulihan, jadi isinya masih data yang sudah diganti.
    void setelahPemulihan_cadanganHariIniDiperbarui()
    {
        Night night;
        auto &shop = night.shop;
        const auto older = shop.context->backup().backupTo(shop.dir.filePath(u"m"_s)).value();
        night.sell();
        shop.reopen();
        const auto today = [&] { return shop.context->backup().inspect(shop.context->backup().daily().first().path).value(); };
        shop.context->scheduler().onStart();
        shop.context->scheduler().waitIdle();
        QVERIFY(today().lastSale);
        QVERIFY(shop.context->restore(older).ok());
        shop.context->scheduler().onQuit();
        QCOMPARE(shop.context->backup().daily().size(), 1);
        QVERIFY(!today().lastSale);
    }

    // Pemulihannya gagal dan data semula dibuka lagi. Penjualan hari itu tetap harus ikut dicadangkan waktu ditutup.
    void setelahPemulihanGagal_cadanganPenutupTetapDibuat()
    {
        UiShop shop;
        shop.reopen(); // pagi hari: belum ada yang berubah sejak dibuka
        shop.context->user = shop.owner();
        shop.context->scheduler().onStart();
        shop.context->scheduler().waitIdle();
        const auto older = shop.context->backup().backupTo(shop.dir.filePath(u"m"_s)).value();
        Cart cart = Cart::fresh();
        cart.lines << CartLine{shop.id("mi"), shop.item("mi").base().id, 1000};
        QVERIFY(shop.context->sales().finalize(cart, {PayMethod::Cash, 3500}, {3500}, shop.context->actor()).ok());
        const auto path = shop.context->backup().databasePath();
        const auto held = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ, FILE_SHARE_READ | FILE_SHARE_WRITE, nullptr, OPEN_EXISTING, 0, nullptr);
        QVERIFY(held != INVALID_HANDLE_VALUE);
        const auto restored = shop.context->restore(older); // filenya tidak bisa diganti
        CloseHandle(held);
        QVERIFY(!restored.ok());
        QVERIFY(shop.context->isOpen());
        shop.context->scheduler().onQuit();
        QVERIFY(shop.context->backup().inspect(shop.context->backup().daily().first().path).value().lastSale);
    }

    void pemulihanGagal_dataSemulaYangTerbuka_data()
    {
        QTest::addColumn<int>("held");
        QTest::newRow("dilepas selagi dikembalikan") << 3700;
        QTest::newRow("masih dipegang") << 4600;
    }

    // Program lain membuka file yang baru terpasang dan memegangnya lebih lama dari yang ditunggu aplikasi. Aplikasinya
    // tidak boleh berjalan memakai isi cadangan sambil bilang data semula sudah kembali.
    void pemulihanGagal_dataSemulaYangTerbuka()
    {
        QFETCH(int, held);
        Night night;
        auto &context = *night.shop.context;
        const auto empty = context.backup().backupTo(night.shop.dir.filePath(u"m"_s)).value();
        context.user = night.shop.owner();
        night.sell();
        const auto path = context.backup().databasePath();
        std::atomic<bool> done = false, grabbed = false;
        std::thread holder([&] {
            const auto old = path + u".lama"_s;
            while (!done && !QFile::exists(old)) // penukarannya belum dimulai
                std::this_thread::yield();
            while (!done) { // tanpa jeda: celahnya hanya sekejap sebelum aplikasinya sendiri membuka file itu
                const auto file = CreateFileW(reinterpret_cast<LPCWSTR>(path.utf16()), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
                if (file == INVALID_HANDLE_VALUE)
                    continue;
                grabbed = true;
                Sleep(DWORD(held));
                CloseHandle(file);
                return;
            }
        });
        const auto restored = context.restore(empty);
        done = true;
        holder.join();
        if (!grabbed)
            QSKIP("Filenya tidak sempat terpegang kali ini");
        // Isi cadangannya tanpa penjualan, dan data semula punya satu. Yang terbuka harus sama dengan yang dikatakan.
        const int expected = restored.ok() ? 0 : 1;
        if (context.isOpen())
            QCOMPARE(context.sales().list(u"2026-12-23"_s).size(), expected);
        night.shop.reopen();
        QCOMPARE(night.shop.context->sales().list(u"2026-12-23"_s).size(), expected);
    }

    // Peringatannya muncul, flashdisknya dipasang, lalu aplikasinya ditutup. Tidak ada yang terjual lagi di antaranya.
    void flashdiskDipasangLaluDitutup_tetapDisalin()
    {
        Night night;
        QTemporaryDir flash;
        const auto folder = flash.filePath(u"Cadangan"_s);
        QFile blocker(folder); // selama ini ada, foldernya tidak bisa dibuat: seperti flashdisk yang belum terpasang
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        QVERIFY(night.shop.context->settings().setBackup({folder, {}, {}}).ok());
        night.scheduler().run();
        night.scheduler().waitIdle();
        QVERIFY(night.scheduler().problem());
        QVERIFY(blocker.remove());
        night.scheduler().onQuit();
        QVERIFY(!night.scheduler().problem());
        QCOMPARE(QDir(folder).entryList(QDir::Files), QStringList{u"KasirStok_2026-12-23.db"_s});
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

    // Pagi hari flashdisknya tertinggal di rumah, siangnya aplikasinya dibuka ulang. Pemilik yang masuk sore tetap harus tahu.
    void flashdiskTidakTerpasang_tetapDiketahuiSetelahDibukaUlang()
    {
        UiShop shop;
        QVERIFY(shop.context->settings().setBackup({u"E:/Cadangan"_s, u"0000-0000"_s, u"Cadangan"_s}).ok());
        shop.context->scheduler().onStart();
        shop.context->scheduler().waitIdle();
        QVERIFY(shop.context->scheduler().problem());
        shop.reopen();
        shop.context->scheduler().onStart();
        shop.context->scheduler().waitIdle();
        QVERIFY(shop.context->scheduler().problem());
        QCOMPARE(shop.context->scheduler().problem()->code, ErrorCode::BackupTargetMissing);
    }

    // Jendelanya baru boleh hilang setelah salinan di flashdisk selesai ditulis, karena setelah itu flashdisknya dicabut.
    void menutupJendela_menungguCadangannya()
    {
        Night night;
        QTemporaryDir flash;
        const auto folder = flash.filePath(u"Cadangan"_s);
        QVERIFY(night.shop.context->settings().setBackup({folder, {}, {}}).ok());
        MainWindow window(*night.shop.context);
        window.enter(night.shop.cashier());
        window.show();
        night.sell();
        bool stillThere = false;
        connect(&night.scheduler(), &BackupScheduler::finished, &window, [&] { stillThere = window.isVisible(); });
        QVERIFY(window.close());
        QCOMPARE(night.finished.size(), 1);
        QVERIFY(stillThere);
        QVERIFY(!window.isVisible());
        const auto copy = QDir(folder).filePath(u"KasirStok_2026-12-23.db"_s);
        QVERIFY(night.shop.context->backup().inspect(copy).value().lastSale);
        night.scheduler().onQuit(); // yang ini terjadi setelah jendelanya hilang
        QCOMPARE(night.finished.size(), 1);

        window.show();
        QVERIFY(window.close()); // tidak ada yang berubah lagi, jadi langsung tertutup
        QCOMPARE(night.finished.size(), 1);
    }

    void menutupJendela_flashdiskTidakAda()
    {
        Night night;
        QTemporaryDir flash;
        const auto folder = flash.filePath(u"Cadangan"_s);
        QFile blocker(folder); // selama ini ada, foldernya tidak bisa dibuat: seperti flashdisk yang belum terpasang
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        QVERIFY(night.shop.context->settings().setBackup({folder, {}, {}}).ok());
        MainWindow window(*night.shop.context);
        window.enter(night.shop.cashier());
        window.show();
        night.sell();
        whenDialog([&](Dialog *dialog) {
            QVERIFY(visibleTexts(dialog).join(u'\n').contains(errorText(*night.scheduler().problem())));
            QVERIFY(blocker.remove()); // flashdisknya dipasang
            clickOn(find<Button>(dialog, u"closing.retry"_s));
        });
        QVERIFY(window.close());
        QCOMPARE(night.finished.size(), 2);
        QCOMPARE(QDir(folder).entryList(QDir::Files), QStringList{u"KasirStok_2026-12-23.db"_s});
    }

    void menutupJendela_tetapBisaDitutup()
    {
        Night night;
        QVERIFY(night.shop.context->settings().setBackup({u"E:/Cadangan"_s, u"0000-0000"_s, u"Cadangan"_s}).ok());
        MainWindow window(*night.shop.context);
        window.enter(night.shop.cashier());
        window.show();
        night.sell();
        whenDialog([](Dialog *dialog) {
            QCOMPARE(dialog->back()->label(), u"Tutup aplikasi"_s);
            clickOn(dialog->back());
        });
        QVERIFY(window.close());
        QCOMPARE(night.finished.size(), 1);
        night.scheduler().onQuit(); // sudah dicoba dan sudah dijawab
        QCOMPARE(night.finished.size(), 1);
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

    // Gagalnya waktu jam komputer terlalu maju. Setelah dibetulkan, percobaan berikutnya tidak menunggu sebulan.
    void gagalWaktuJamnyaMaju_dicobaLagiSetelahDibetulkan()
    {
        Night night;
        const auto folder = night.shop.context->backup().folder();
        QDir(folder).removeRecursively();
        QFile blocker(folder);
        QVERIFY(blocker.open(QIODevice::WriteOnly));
        blocker.close();
        night.shop.clock->t = QDateTime({2027, 1, 23}, {9, 0});
        night.scheduler().onStart();
        QTRY_COMPARE(night.finished.size(), 1);
        QVERIFY(blocker.remove());
        night.shop.clock->t = QDateTime({2026, 12, 23}, {9, 0});
        night.scheduler().checkDay();
        QTRY_COMPARE(night.finished.size(), 2);
        QCOMPARE(night.files(), QStringList{u"KasirStok_2026-12-23.db"_s});
    }

    void salinanManual_diBelakangLayar()
    {
        Night night;
        QTemporaryDir other;
        QSignalSpy copied(&night.scheduler(), &BackupScheduler::copied);
        QElapsedTimer timer;
        timer.start();
        night.scheduler().copyTo(other.path());
        QVERIFY2(timer.elapsed() < 30, qPrintable(QString::number(timer.elapsed())));
        QVERIFY(night.scheduler().isRunning());
        QTRY_COMPARE(copied.size(), 1);
        QVERIFY(!night.scheduler().isRunning());
        QCOMPARE(QDir(other.path()).entryList({u"KasirStok_2026-12-23_*.db"_s}).size(), 1);
        QVERIFY(night.files().isEmpty()); // bukan cadangan harian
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
