#pragma once

#include "core/catalog.h"

#include <functional>

class QWidget;

namespace ks {

struct QuantityChoice
{
    qint64 unitId = 0;
    Milli qty = 0;
};

std::optional<QuantityChoice> askQuantity(QWidget *parent, const Item &item, qint64 unitId, std::optional<Milli> current,
                                          Rupiah weighStep, const std::function<Result<void>(const QuantityChoice &)> &check);

} // namespace ks
