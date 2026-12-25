#pragma once

#include "app/appcontext.h"

class QWidget;

namespace ks {

struct Installment
{
    Rupiah amount = 0;
    Rupiah left = 0;
};

std::optional<Installment> receiveInstallment(QWidget *parent, AppContext &context, const Customer &customer);

} // namespace ks
