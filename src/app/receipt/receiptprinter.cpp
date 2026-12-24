#include "app/receipt/receiptprinter.h"

#include "app/receipt/receiptpainter.h"
#include "app/receipt/windowsprinting.h"

namespace ks {

ReceiptPrinter::ReceiptPrinter(QObject *parent)
    : QObject(parent), m_sender([](const ReceiptPainter &receipt, const QString &name) { return printOnWindows(receipt, name); })
{
    m_worker.moveToThread(&m_thread);
    m_thread.setObjectName(QStringLiteral("struk"));
    m_thread.start();
}

ReceiptPrinter::~ReceiptPrinter()
{
    m_thread.requestInterruption(); // yang sudah terkirim tidak perlu dipantau lagi
    QMetaObject::invokeMethod(&m_worker, [this] { m_thread.quit(); }); // setelah semua yang masih mengantre
    m_thread.wait();
}

void ReceiptPrinter::setSender(Sender sender)
{
    m_sender = std::move(sender);
}

void ReceiptPrinter::print(const Receipt &receipt, const ReceiptSettings &settings)
{
    if (settings.printerName.isEmpty()) {
        QMetaObject::invokeMethod(this, [this, receipt] { done(receipt, Error{ErrorCode::PrinterNotSet}); }, Qt::QueuedConnection);
        return;
    }
    m_unprinted.remove(receipt.saleId); // sampai terbukti gagal, cetakan berikutnya adalah Salinan
    emit sending(receipt, settings);
    QMetaObject::invokeMethod(&m_worker, [this, receipt, sender = m_sender, name = settings.printerName,
                                          painter = ReceiptPainter(receipt, settings.paperMm)] {
        const auto error = sender(painter, name);
        QMetaObject::invokeMethod(this, [this, receipt, error] { done(receipt, error); });
    });
}

void ReceiptPrinter::done(const Receipt &receipt, const std::optional<Error> &error)
{
    if (error)
        qWarning("Struk %lld belum tercetak: %s", receipt.saleId, qPrintable(error->detail));
    if (error && !receipt.copy)
        m_unprinted.insert(receipt.saleId);
    emit finished(receipt.saleId, error);
}

} // namespace ks
