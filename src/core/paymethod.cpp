#include "core/paymethod.h"

#include <QCoreApplication>

namespace ks {

namespace {
struct PayText
{
    Q_DECLARE_TR_FUNCTIONS(PayMethod)
};
}

QString payMethodText(PayMethod method)
{
    switch (method) {
    case PayMethod::Cash:
        return PayText::tr("Tunai");
    case PayMethod::Qris:
        return PayText::tr("QRIS");
    case PayMethod::Transfer:
        return PayText::tr("Transfer");
    case PayMethod::Debt:
        return PayText::tr("Kasbon");
    }
    return {};
}

} // namespace ks
