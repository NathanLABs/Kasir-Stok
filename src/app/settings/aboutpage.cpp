#include "app/settings/aboutpage.h"

#include "app/credits.h"
#include "app/ui/controls.h"
#include "app/ui/dialog.h"
#include "app/ui/flowlayout.h"

#include <QCoreApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFile>
#include <QPlainTextEdit>
#include <QUrl>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

void showLicense(QWidget *parent, const QString &name, const QString &file)
{
    QFile text(u":/licenses/"_s + file);
    if (!text.exists())
        text.setFileName(u":/fonts/"_s + file);
    (void)text.open(QIODevice::ReadOnly);
    Dialog dialog(parent, name);
    auto *view = new QPlainTextEdit(QString::fromUtf8(text.readAll()));
    view->setObjectName(u"license.text"_s);
    view->setReadOnly(true);
    view->setFixedHeight(420);
    view->setStyleSheet(u"font-size: 14px; font-weight: 400; padding: 8px"_s);
    dialog.addWidget(view);
    dialog.exec();
}

} // namespace

AboutPage::AboutPage(AppContext &context) : SettingsPage(context)
{
    auto *name = makeLabel(u"Kasir Stok "_s + QCoreApplication::applicationVersion(), "title");
    auto *credits = makeLabel({});
    auto *license = makeLabel({}, "soft");
    auto *partsTitle = makeLabel({}, "heading");
    auto *parts = makeLabel({});
    auto *source = makeLabel({}, "soft");
    source->setTextInteractionFlags(Qt::TextSelectableByMouse);
    auto *dataTitle = makeLabel({}, "heading");
    auto *where = makeLabel({}, "soft");
    auto *open = new Button;
    for (auto *label : {credits, license, parts, source, where})
        label->setWordWrap(true);

    auto *page = new QVBoxLayout(this);
    page->setContentsMargins(0, 0, 0, 0);
    page->setSpacing(14);
    auto *about = addCard(page, name);
    about->addWidget(credits);
    about->addWidget(license);
    auto *components = addCard(page, partsTitle);
    components->addWidget(parts);
    components->addWidget(source);
    auto *buttons = new QWidget;
    auto *flow = new FlowLayout(buttons, 8);
    const std::pair<QString, QString> licenses[] = {{u"MIT"_s, u"MIT.txt"_s},
                                                    {u"LGPL 3"_s, u"LGPL-3.0.txt"_s},
                                                    {u"GPL 3"_s, u"GPL-3.0.txt"_s},
                                                    {u"OFL 1.1"_s, u"OFL.txt"_s},
                                                    {u"miniz"_s, u"miniz.txt"_s}};
    int index = 0;
    QList<std::pair<Button *, QString>> labels;
    for (const auto &[title, file] : licenses) {
        auto *button = new Button({}, buttons);
        button->setObjectName(u"about.license.%1"_s.arg(index++));
        connect(button, &QPushButton::clicked, this, [this, title, file] { showLicense(this, tr("Lisensi %1").arg(title), file); });
        flow->addWidget(button);
        labels << std::pair(button, title);
    }
    components->addWidget(buttons);
    auto *place = addCard(page, dataTitle);
    place->addWidget(where);
    place->addWidget(open, 0, Qt::AlignLeft);
    page->addStretch();

    const auto folder = QDir::toNativeSeparators(context.dataDir());
    connect(open, &QPushButton::clicked, this, [folder] { QDesktopServices::openUrl(QUrl::fromLocalFile(folder)); });
    live([=] {
        credits->setText(freeText() + u'\n' + copyrightText() + u'\n' + madeByText());
        license->setText(tr("Lisensinya MIT: boleh dipakai, diubah, dan dibagikan lagi, asal keterangan hak ciptanya tetap disertakan."));
        partsTitle->setText(tr("Dibuat dengan"));
        parts->setText(tr("Qt %1 (LGPL versi 3), SQLite (domain publik), miniz (MIT), dan huruf Plus Jakarta Sans (OFL 1.1). Qt dipasang sebagai file DLL "
                          "terpisah, jadi boleh diganti dengan buatan sendiri yang cocok.")
                           .arg(QString::fromLatin1(qVersion())));
        const auto version = QString::fromLatin1(qVersion());
        source->setText(tr("Kode sumber Qt: %1").arg(u"https://download.qt.io/official_releases/qt/%1/%2/"_s.arg(version.section(u'.', 0, 1), version)));
        for (const auto &[button, title] : labels)
            button->setLabel(tr("Lisensi %1").arg(title));
        dataTitle->setText(tr("Data toko"));
        where->setText(tr("Disimpan di %1. Menghapus aplikasi tidak menghapus datanya.").arg(breakablePath(folder)));
        open->setLabel(tr("Buka foldernya"));
    });
}

} // namespace ks
