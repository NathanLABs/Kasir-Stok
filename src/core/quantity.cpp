#include "core/quantity.h"

using namespace Qt::StringLiterals;

namespace ks {

std::optional<Milli> parseQty(QStringView s, SellKind kind, bool allowZero)
{
    s = s.trimmed();
    Milli whole = 0;
    Milli fraction = 0;
    int wholeDigits = 0;
    int fractionDigits = -1; // -1: belum ada koma
    for (const QChar c : s) {
        if (c >= u'0' && c <= u'9') {
            const int digit = c.unicode() - u'0';
            if (fractionDigits < 0) {
                whole = whole * 10 + digit;
                ++wholeDigits;
                if (whole > kMaxQty / 1000)
                    return {};
            } else {
                if (++fractionDigits > 3)
                    return {};
                fraction = fraction * 10 + digit;
            }
        } else if ((c == u'.' || c == u',') && kind != SellKind::Count && fractionDigits < 0) {
            fractionDigits = 0;
        } else {
            return {};
        }
    }
    if (wholeDigits == 0 && fractionDigits <= 0)
        return {};
    for (int i = qMax(fractionDigits, 0); i < 3; ++i)
        fraction *= 10;
    const Milli q = whole * 1000 + fraction;
    if (q > kMaxQty || (q == 0 && !allowZero))
        return {};
    return q;
}

QString formatQty(Milli q)
{
    const Milli size = q < 0 ? -q : q;
    QString text = formatRupiah(size / 1000);
    if (const auto rest = size % 1000) {
        QString decimals = QString::number(rest).rightJustified(3, u'0');
        while (decimals.endsWith(u'0'))
            decimals.chop(1);
        text += u',' + decimals;
    }
    if (q < 0)
        text.prepend(QChar(0x2212));
    return text;
}

} // namespace ks
