#include "app/receipt/receiptpainter.h"

#include "app/language.h"

#include <QCoreApplication>
#include <QPainter>
#include <QPdfWriter>
#include <QSaveFile>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

struct ReceiptText
{
    Q_DECLARE_TR_FUNCTIONS(Receipt)
};

} // namespace

ReceiptPainter::ReceiptPainter(const Receipt &r, int paperMm)
    : PaperPainter(ReceiptText::tr("Struk %1").arg(receiptNumber(r.number)), paperMm)
{
    logo(r.logo);
    centered(r.shop.name, kShop);
    centered(r.shop.address, kNormal);
    if (!r.shop.phone.isEmpty())
        centered(ReceiptText::tr("Telp. %1").arg(r.shop.phone), kNormal);
    rule();
    pair(uiShortDate(r.at.date()) + u' ' + uiTime(r.at), ReceiptText::tr("No. %1").arg(receiptNumber(r.number)));
    pair(ReceiptText::tr("Kasir: %1").arg(r.cashier), r.copy ? ReceiptText::tr("Salinan") : QString());
    if (r.voidedAt) {
        const auto time = r.voidedAt->date() == r.at.date() ? uiTime(*r.voidedAt)
                                                            : uiShortDate(r.voidedAt->date()) + u' ' + uiTime(*r.voidedAt);
        stamp(ReceiptText::tr("Transaksi dibatalkan %1").arg(time));
    } else {
        rule();
    }
    items(r.lines);
    rule();
    if (r.discount > 0) {
        pair(ReceiptText::tr("Subtotal"), formatRupiah(r.subtotal));
        pair(ReceiptText::tr("Diskon"), formatRupiah(-r.discount));
    }
    pair(ReceiptText::tr("Total"), formatRupiah(r.total, true), kTotal);
    switch (r.method) {
    case PayMethod::Cash:
        pair(ReceiptText::tr("Tunai"), formatRupiah(r.tendered));
        pair(ReceiptText::tr("Kembalian"), formatRupiah(r.change));
        break;
    case PayMethod::Qris:
        pair(ReceiptText::tr("QRIS"), formatRupiah(r.total));
        break;
    case PayMethod::Transfer:
        pair(ReceiptText::tr("Transfer"), formatRupiah(r.total));
        break;
    case PayMethod::Debt:
        if (r.tendered > 0)
            pair(ReceiptText::tr("Dibayar"), formatRupiah(r.tendered));
        pair(ReceiptText::tr("Kasbon %1").arg(r.customer), formatRupiah(r.debt));
        break;
    }
    returned(r);
    if (!r.shop.footer.simplified().isEmpty()) {
        rule();
        centered(r.shop.footer, kNormal);
    }
    finish();
}

void ReceiptPainter::returned(const Receipt &r)
{
    if (r.returns.isEmpty())
        return;
    rule();
    Rupiah left = r.total;
    for (const auto &back : r.returns) {
        const auto day = back.at.date() == r.at.date() ? QString() : u" ("_s + uiShortDate(back.at.date()) + u')';
        for (const auto &line : back.lines)
            pair(ReceiptText::tr("Retur %1 %2 %3").arg(formatQty(line.qty), line.unit, line.name) + day, formatRupiah(-line.amount));
        left -= back.total;
    }
    pair(ReceiptText::tr("Total setelah retur"), formatRupiah(left, true));
}

void ReceiptPainter::items(const QList<ReceiptLine> &lines)
{
    const auto quantity = [](const ReceiptLine &line) {
        return u"%1 %2 \u00d7 %3"_s.arg(formatQty(line.qty), line.unit, formatRupiah(line.unitPrice));
    };
    qreal quantityWidth = 0, amountWidth = 0;
    for (const auto &line : lines) {
        quantityWidth = qMax(quantityWidth, widthOf(quantity(line), kNormal));
        amountWidth = qMax(amountWidth, widthOf(formatRupiah(line.amount), kNormal));
    }
    const qreal nameWidth = m_width - quantityWidth - amountWidth - 2 * kColumnGap;
    const bool columns = m_paperMm >= 80 && nameWidth >= 24;

    for (const auto &line : lines) {
        if (columns) {
            const qreal height = lineHeight(kNormal);
            addLine({m_left + nameWidth + kColumnGap, m_height, quantityWidth, height}, quantity(line), kNormal, Qt::AlignRight);
            addLine({m_left + m_width - amountWidth, m_height, amountWidth, height}, formatRupiah(line.amount), kNormal, Qt::AlignRight);
            for (const auto &part : wrap(line.name, kNormal, nameWidth)) {
                addLine({m_left, m_height, nameWidth, height}, part, kNormal, Qt::AlignLeft);
                m_height += height;
            }
        } else {
            pair(line.name, {});
            pair(quantity(line), formatRupiah(line.amount));
        }
        m_height += 0.6;
    }
}

Result<void> saveReceiptPdf(const Receipt &receipt, int paperMm, const QString &path)
{
    const ReceiptPainter painter(receipt, paperMm);
    QSaveFile file(path);
    if (!file.open(QIODevice::WriteOnly))
        return Error{ErrorCode::SaveFailed, {}, file.errorString()};
    {
        QPdfWriter writer(&file);
        writer.setCreator(u"Kasir Stok"_s);
        writer.setTitle(painter.title());
        writer.setResolution(600);
        writer.setPageLayout(QPageLayout(QPageSize(painter.sizeMm(), QPageSize::Millimeter, painter.title(), QPageSize::ExactMatch),
                                         QPageLayout::Portrait, {}));
        QPainter p(&writer);
        painter.paint(p, 600 / 25.4);
    }
    if (!file.commit())
        return Error{ErrorCode::SaveFailed, {}, file.errorString()};
    return {};
}

} // namespace ks
