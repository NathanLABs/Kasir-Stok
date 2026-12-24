#pragma once

#include "app/ui/dialog.h"
#include "core/catalog.h"

namespace ks {

// Pertanyaan ya atau kembali. action menyebut tindakannya, misalnya "Buang keranjang".
bool confirm(QWidget *parent, const QString &title, const QString &text, const QString &action,
             Button::Kind kind = Button::Kind::Main);

// Modal di atas harga jual biasanya kelebihan satu nol, atau barcode yang masuk ke isian harga. Benar kalau modalnya
// wajar, atau memang segitu.
bool confirmCost(QWidget *parent, const Item &item, Rupiah unitCost);

} // namespace ks
