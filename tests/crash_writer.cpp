// Berjualan terus-menerus. Nomor transaksi dicetak hanya setelah penjualannya dinyatakan tersimpan.
#include "core/auth.h"
#include "core/catalog.h"
#include "core/customers.h"
#include "core/drafts.h"
#include "core/returns.h"
#include "core/sales.h"
#include "core/shifts.h"
#include "core/stock.h"

#include <QCoreApplication>

#include <cstdio>

using namespace ks;

int main(int argc, char *argv[])
{
    QCoreApplication app(argc, argv);
    auto opened = Database::open(app.arguments().value(1));
    if (!opened.ok())
        return 1;
    auto db = opened.take();
    const Clock clock;
    AuthService auth(*db, clock);
    CatalogService catalog(*db, clock, auth);
    StockService stock(*db, clock, auth);
    Settings settings(*db);
    SaleService sales(*db, clock, auth, settings);
    DraftService drafts(*db, clock);
    const Actor owner{auth.users().last().id};
    const auto items = catalog.search({}, {});
    ShiftService shifts(*db, clock);
    CustomerService customers(*db, clock, auth);
    ReturnService returns(*db, clock, auth);
    const auto known = customers.list();
    const auto ani = known.isEmpty() ? customers.save({0, QStringLiteral("Bu Ani")}, owner).value() : known.first().id;

    for (int i = 0;; ++i) {
        Cart cart = Cart::fresh();
        for (int k = 0; k < 4; ++k) {
            const auto &item = items[(i * 5 + k * 7) % items.size()];
            cart.lines << CartLine{item.id, item.base().id, 1000};
            (void)stock.receive(item.id, item.base().id, 1000, 500 + i, owner);
        }
        (void)drafts.saveActive(cart);
        const auto total = sales.price(cart).total;
        if (const auto shift = shifts.current(); shift && i % 11 == 0)
            (void)shifts.close(shift->expected + 500, shift->expected, {}, owner);
        else if (!shift)
            (void)shifts.open(100'000, owner);
        const auto r = sales.finalize(cart, i % 4 == 1 ? PaymentInput{PayMethod::Debt, total / 3, ani} : PaymentInput{PayMethod::Cash, total},
                                      {total, true}, owner);
        if (!r.ok())
            return 2;
        std::printf("%lld\n", static_cast<long long>(r.value().saleId));
        std::fflush(stdout);
        if (i % 3 == 0)
            (void)sales.voidSale(r.value().saleId, VoidReason::WrongItem, {}, PayMethod::Cash, owner);
        else
            (void)returns.save({r.value().saleId, {{returns.lines(r.value().saleId).first().saleLineId, 1000}},
                                i % 2 ? ReturnReason::Damaged : ReturnReason::WrongItem}, owner);
        if (const auto debt = debtOf(*db, ani); debt > 0)
            (void)customers.payInstallment(ani, debt / 2 + 1, PayMethod::Cash, owner);
    }
}
