#pragma once

#include "app/ui/dialog.h"
#include "core/catalog.h"

namespace ks {

bool confirm(QWidget *parent, const QString &title, const QString &text, const QString &action,
             Button::Kind kind = Button::Kind::Main);

QString clockTitle();
QString clockReason();
bool confirmClock(QWidget *parent);

// modal di atas harga jual biasanya salah ketik
bool confirmCost(QWidget *parent, const Item &item, Rupiah unitCost);

} // namespace ks
