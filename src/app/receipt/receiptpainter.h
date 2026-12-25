#pragma once

#include "app/receipt/paperpainter.h"
#include "core/sales.h"

namespace ks {

class ReceiptPainter : public PaperPainter
{
public:
    ReceiptPainter(const Receipt &receipt, int paperMm);

private:
    void items(const QList<ReceiptLine> &lines);
    void returned(const Receipt &receipt);
};

Result<void> saveReceiptPdf(const Receipt &receipt, int paperMm, const QString &path);

} // namespace ks
