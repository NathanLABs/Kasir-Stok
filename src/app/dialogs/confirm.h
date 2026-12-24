#pragma once

#include "app/ui/dialog.h"

namespace ks {

// Pertanyaan ya atau kembali. action menyebut tindakannya, misalnya "Buang keranjang".
bool confirm(QWidget *parent, const QString &title, const QString &text, const QString &action,
             Button::Kind kind = Button::Kind::Main);

} // namespace ks
