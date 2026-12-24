#include "app/receipt/example.h"

#include <QCoreApplication>

namespace ks {

namespace {

struct ExampleText
{
    Q_DECLARE_TR_FUNCTIONS(ExampleReceipt)
};

} // namespace

Receipt exampleReceipt(const Settings &settings, const QDateTime &at, const QString &cashier)
{
    Receipt r;
    r.shop = settings.shop();
    r.logo = settings.asset(AssetKey::Logo);
    r.at = at;
    r.cashier = cashier;
    r.lines = {{ExampleText::tr("Beras ramos"), ExampleText::tr("kg"), 3000, 15000, 45000},
               {ExampleText::tr("Mi goreng instan"), ExampleText::tr("pcs"), 5000, 3500, 17500}};
    r.subtotal = 62'500;
    r.discount = 2500;
    r.total = 60'000;
    r.tendered = 100'000;
    r.change = 40'000;
    return r;
}

} // namespace ks
