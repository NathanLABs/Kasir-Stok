#include "core/numbertext.h"

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kMostDigits = 18;
constexpr int kNoise = 9; // ekor pecahan biner baru muncul jauh di belakang

std::optional<std::int64_t> scaled(QStringView text, int shift)
{
    text = text.trimmed();
    const bool negative = text.startsWith(u'-');
    if (negative || text.startsWith(u'+'))
        text = text.sliced(1);
    const auto e = text.indexOf(u'E', 0, Qt::CaseInsensitive);
    int exponent = shift;
    if (e >= 0) {
        bool number = false;
        exponent += text.sliced(e + 1).toInt(&number);
        if (!number || qAbs(exponent) > 400)
            return {};
        text = text.first(e);
    }
    QString digits;
    bool point = false, any = false;
    for (const QChar c : text) {
        if (c == u'.' && !point) {
            point = true;
        } else if (c >= u'0' && c <= u'9') {
            any = true;
            exponent -= point;
            if (!digits.isEmpty() || c != u'0')
                digits += c;
        } else {
            return {};
        }
    }
    if (!any)
        return {};
    if (digits.isEmpty())
        return 0;

    QString whole, rest;
    if (exponent >= 0) {
        if (digits.size() + exponent > kMostDigits)
            return {};
        whole = digits + QString(exponent, u'0');
    } else {
        const auto padded = digits.rightJustified(1 - exponent, u'0');
        whole = padded.first(padded.size() + exponent);
        rest = padded.sliced(padded.size() + exponent).leftJustified(kNoise, u'0').first(kNoise);
    }
    if (whole.size() > kMostDigits)
        return {};
    auto value = whole.toLongLong();
    if (rest == QString(kNoise, u'9'))
        ++value;
    else if (!rest.isEmpty() && rest != QString(kNoise, u'0'))
        return {};
    return negative ? -value : value;
}

} // namespace

std::optional<std::int64_t> wholeFromNumber(QStringView text)
{
    return scaled(text, 0);
}

std::optional<Milli> milliFromNumber(QStringView text)
{
    return scaled(text, 3);
}

} // namespace ks
