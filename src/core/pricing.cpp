#include "core/pricing.h"

#include <algorithm>
#include <numeric>

namespace ks {

Rupiah lineTotal(Rupiah unitPrice, Milli qty, Rupiah step)
{
    if (step > 1) {
        // Sekali hitung. Membulatkan ke rupiah dulu bisa menaikkan 10.549,5 menjadi 10.600.
        if (const Rupiah rounded = mulDivRound(unitPrice, qty, 1000 * step) * step)
            return rounded;
    }
    return mulDivRound(unitPrice, qty, 1000);
}

std::vector<Rupiah> allocateDiscount(Rupiah discount, const std::vector<Rupiah> &lines)
{
    std::vector<Rupiah> shares(lines.size(), 0);
    const Rupiah total = std::accumulate(lines.begin(), lines.end(), Rupiah(0));
    if (total == 0)
        return shares;

    std::vector<Rupiah> remainders(lines.size(), 0);
    Rupiah left = discount;
    for (size_t i = 0; i < lines.size(); ++i) {
        const auto part = mulDiv(discount, lines[i], total);
        shares[i] = part.quotient;
        remainders[i] = part.remainder;
        left -= part.quotient;
    }
    std::vector<size_t> order(lines.size());
    std::iota(order.begin(), order.end(), size_t(0));
    std::stable_sort(order.begin(), order.end(), [&](size_t a, size_t b) { return remainders[a] > remainders[b]; });
    for (size_t i = 0; left > 0; ++i, --left)
        ++shares[order[i]];
    return shares;
}

bool looksMistyped(Rupiah total, Rupiah tendered)
{
    constexpr Rupiah kPlausible = 1'000'000;
    return tendered - total >= std::max(kPlausible, total);
}

std::vector<Rupiah> quickCash(Rupiah total)
{
    std::vector<Rupiah> amounts;
    for (const Rupiah note : {10'000, 50'000, 100'000}) {
        const Rupiah amount = (total / note + 1) * note;
        if (std::find(amounts.begin(), amounts.end(), amount) == amounts.end())
            amounts.push_back(amount);
    }
    std::sort(amounts.begin(), amounts.end());
    return amounts;
}

} // namespace ks
