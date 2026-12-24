#include "app/backupscheduler.h"
#include "app/language.h"
#include "app/logging.h"
#include "app/mainwindow.h"
#include "app/singleinstance.h"
#include "app/startup.h"
#include "app/ui/theme.h"

#include <QApplication>

using namespace ks;
using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    QApplication::setApplicationName(u"Kasir Stok"_s);
    QApplication::setApplicationVersion(QStringLiteral(KS_VERSION));

    const auto dataDir = AppContext::defaultDataDir();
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
    context->scheduler().onStart();
    const int code = QApplication::exec();
    instance.release(); // aplikasinya sudah boleh dibuka lagi selagi cadangan terakhir ditulis
    context->scheduler().onQuit();
    return code;
}
