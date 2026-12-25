#pragma once

#include "core/catalog.h"

class QWidget;

namespace ks {

struct PackChoice
{
    ItemUnit unit;
    bool removed = false;
};

std::optional<PackChoice> askPack(QWidget *parent, SellKind kind, const QString &baseUnit, const std::optional<ItemUnit> &current,
                                  const QStringList &takenNames);

} // namespace ks
