#include "app/backupscheduler.h"
#include "app/language.h"
#include "app/logging.h"
#include "app/mainwindow.h"
#include "app/singleinstance.h"
#include "app/smoke.h"
#include "app/startup.h"
#include "app/ui/theme.h"

#include <QApplication>
#include <QTimer>

#include <windows.h>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

// Dihitung sejak Windows membuat prosesnya, termasuk memuat semua DLL.
qint64 millisecondsSinceLaunch()
{
    FILETIME created, exited, kernel, user, now;
    GetProcessTimes(GetCurrentProcess(), &created, &exited, &kernel, &user);
    GetSystemTimeAsFileTime(&now);
    const auto ticks = [](const FILETIME &t) { return (qint64(t.dwHighDateTime) << 32) | t.dwLowDateTime; };
    return (ticks(now) - ticks(created)) / 10'000;
}

} // namespace

int main(int argc, char *argv[])
{
    // Installer melihat tanda ini untuk tahu bahwa aplikasinya sedang berjalan.
    CreateMutexW(nullptr, FALSE, L"KasirStok.Berjalan");
    QApplication app(argc, argv);
    QApplication::setApplicationName(u"Kasir Stok"_s);
    QApplication::setApplicationVersion(QStringLiteral(KS_VERSION));

    const auto dataDir = AppContext::defaultDataDir();
    if (QApplication::arguments().contains(u"--smoke"_s)) {
        theme::apply(app);
        return runSmoke(dataDir);
    }
    SingleInstance instance(dataDir);
    if (!instance.isFirst())
        return 0;
    const Logging logging(dataDir);
    theme::apply(app);
    LanguageManager language;
    language.set(LanguageManager::initial({}, QLocale::system()));

    auto context = openWithRecovery(dataDir, nullptr);
    if (!context)
        return 1;
    language.set(LanguageManager::initial(context->settings().language(), QLocale::system()));

    MainWindow window(*context);
    QObject::connect(&instance, &SingleInstance::activated, &window, [&window] {
        window.setWindowState(window.windowState() & ~Qt::WindowMinimized);
        window.raise();
        window.activateWindow();
    });
    window.start();
    window.showMaximized();
    QTimer::singleShot(0, &window, [] { qInfo("Siap dalam %lld ms", millisecondsSinceLaunch()); }); // layarnya sudah tergambar
    context->scheduler().onStart();
    const int code = QApplication::exec();
    instance.release(); // aplikasinya sudah boleh dibuka lagi selagi cadangan terakhir ditulis
    context->scheduler().onQuit();
    return code;
}
