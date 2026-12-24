#include "app/dialogs/unsaved.h"

#include "app/ui/dialog.h"

#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

struct UnsavedText
{
    Q_DECLARE_TR_FUNCTIONS(UnsavedDialog)
};

} // namespace

Unsaved askUnsaved(QWidget *parent, const QString &question)
{
    Dialog dialog(parent, UnsavedText::tr("Perubahan belum disimpan"));
    dialog.addText(question);
    auto answer = Unsaved::Stay;
    auto *discard = dialog.addChoice(UnsavedText::tr("Buang perubahan"), Button::Kind::Danger);
    discard->setObjectName(u"unsaved.discard"_s);
    QObject::connect(discard, &QPushButton::clicked, &dialog, [&] {
        answer = Unsaved::Discard;
        dialog.reject();
    });
    dialog.addAction(UnsavedText::tr("Simpan"))->setFocus();
    if (dialog.exec() == QDialog::Accepted)
        answer = Unsaved::Save;
    return answer;
}

} // namespace ks
