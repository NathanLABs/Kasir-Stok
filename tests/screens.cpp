// Memotret layar aplikasi ke berkas PNG, untuk dibandingkan dengan rancangannya. Bukan tes.
//   screens <folder> [-en] [-kecil] [nama ...]     -kecil: layar terkecil yang didukung
#include "scenes.h"

using namespace Qt::StringLiterals;

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    ks::theme::apply(app);
    ks::LanguageManager language;
    auto arguments = app.arguments().sliced(1);
    if (arguments.removeAll(u"-en"_s) > 0)
        language.set(u"en"_s);
    SceneOptions options;
    if (arguments.removeAll(u"-kecil"_s) > 0)
        options.size = {1280, 640};
    options.folder = arguments.value(0, u"."_s);
    QDir().mkpath(options.folder);
    const auto names = arguments.size() > 1 ? arguments.sliced(1) : sceneNames();
    for (const auto &name : names)
        runScene(name, options);
    return 0;
}
