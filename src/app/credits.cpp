#include "app/credits.h"

#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

const auto kAuthor = u"Nathan William Tjang"_s;

struct CreditText
{
    Q_DECLARE_TR_FUNCTIONS(Credits)
};

} // namespace

QString freeText()
{
    return CreditText::tr("Aplikasi ini gratis.");
}

QString copyrightText()
{
    return u"\u00a9 2026 "_s + kAuthor;
}

QString madeByText()
{
    return CreditText::tr("Aplikasi ini dibuat oleh %1.").arg(kAuthor);
}

} // namespace ks
