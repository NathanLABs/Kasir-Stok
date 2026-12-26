#pragma once

#include "core/customers.h"
#include "core/sales.h"
#include "core/stock.h"

namespace ks {

QString voidReasonText(VoidReason reason);
QString returnReasonText(ReturnReason reason);
QString correctionReasonText(CorrectionReason reason);
QString moveReasonText(const StockMove &move);

QString debtText(const DebtEntry &entry);
// "Kurang" "1.000", "Lebih" "500", atau "Selisih" "Pas"
std::pair<QString, QString> differenceText(Rupiah difference);
QString countedText(int counts);
QString refundText(const Refund &refund, const QString &customer);
QString forgivenText(const Refund &refund);
QString moneyBackText(const MoneyBack &back);

} // namespace ks
