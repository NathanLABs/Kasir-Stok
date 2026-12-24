#include "app/dialogs/confirm.h"

namespace ks {

bool confirm(QWidget *parent, const QString &title, const QString &text, const QString &action, Button::Kind kind)
{
    Dialog dialog(parent, title);
    if (!text.isEmpty())
        dialog.addText(text);
    dialog.addAction(action, kind);
    dialog.preferBack();
    return dialog.exec() == QDialog::Accepted;
}

} // namespace ks
