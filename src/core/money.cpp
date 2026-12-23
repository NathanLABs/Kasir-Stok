#include "core/money.h"

#include <intrin.h>

#include <limits>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr Rupiah kMaxParsed = 999'999'999'999;
constexpr QChar kMinus(0x2212);

QString grouped(std::uint64_t v)
{
    QString digits = QString::number(v);
    for (qsizetype i = digits.size() - 3; i > 0; i -= 3)
        digits.insert(i, u'.');
    return digits;
}

// (a * b + extra) / c
Division divide(std::int64_t a, std::int64_t b, std::int64_t c, unsigned __int64 extra)
{
    Q_ASSERT(a >= 0 && b >= 0 && c > 0);
    const auto divisor = static_cast<unsigned __int64>(c);
    unsigned __int64 high = 0;
    unsigned __int64 low = _umul128(static_cast<unsigned __int64>(a), static_cast<unsigned __int64>(b), &high);
    low += extra;
    if (low < extra)
        ++high;
    if (high >= divisor) // tidak muat 64-bit; tidak tercapai dengan batas isian aplikasi
        return {std::numeric_limits<std::int64_t>::max(), 0};
    unsigned __int64 remainder = 0;
    const auto quotient = _udiv128(high, low, divisor, &remainder);
    return {static_cast<std::int64_t>(quotient), static_cast<std::int64_t>(remainder)};
}

} // namespace

Division mulDiv(std::int64_t a, std::int64_t b, std::int64_t c)
{
    return divide(a, b, c, 0);
}

std::int64_t mulDivRound(std::int64_t a, std::int64_t b, std::int64_t c)
{
    return divide(a, b, c, static_cast<unsigned __int64>(c) / 2).quotient;
}

Rupiah roundToStep(Rupiah v, Rupiah step)
{
    if (step <= 1)
        return v;
    const Rupiah rounded = mulDivRound(v, 1, step) * step;
    return rounded == 0 ? v : rounded;
}

QString formatRupiah(Rupiah v, bool prefix)
{
    QString text = grouped(v < 0 ? 0 - static_cast<std::uint64_t>(v) : static_cast<std::uint64_t>(v));
    if (prefix)
        text.prepend("Rp"_L1);
    if (v < 0)
        text.prepend(kMinus);
    return text;
}

std::optional<Rupiah> parseRupiah(QStringView s)
{
    s = s.trimmed();
    if (s.startsWith("Rp"_L1, Qt::CaseInsensitive))
        s = s.sliced(2).trimmed();
    if (s.isEmpty())
        return {};

    // Titik atau koma hanya sah sebagai pemisah ribuan: kelompok pertama 1-3 angka, sisanya tepat 3.
    QChar separator;
    qsizetype run = 0;
    Rupiah value = 0;
    for (const QChar c : s) {
        if (c >= u'0' && c <= u'9') {
            value = value * 10 + (c.unicode() - u'0');
            if (value > kMaxParsed)
                return {};
            ++run;
        } else if (c == u'.' || c == u',') {
            const bool first = separator.isNull();
            if ((!first && c != separator) || run == 0 || run > 3 || (!first && run != 3))
                return {};
            separator = c;
            run = 0;
        } else {
            return {};
        }
    }
    if (!separator.isNull() && run != 3)
        return {};
    return value;
}

} // namespace ks
