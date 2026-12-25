#pragma once

#include "core/sales.h"

#include <QObject>
#include <QSet>
#include <QThread>

#include <functional>

namespace ks {

class ReceiptPainter;

// antre di belakang, jualan gak nunggu printer
class ReceiptPrinter : public QObject
{
    Q_OBJECT
public:
    using Sender = std::function<std::optional<Error>(const ReceiptPainter &receipt, const QString &printerName)>;

    explicit ReceiptPrinter(QObject *parent = nullptr);
    ~ReceiptPrinter() override;

    void setSender(Sender sender);
    void print(const Receipt &receipt, const ReceiptSettings &settings);

    // belum pernah keluar, jadi bukan Salinan
    bool isUnprinted(qint64 saleId) const { return m_unprinted.contains(saleId); }
    void markUnprinted(qint64 saleId) { m_unprinted.insert(saleId); }

signals:
    void sending(const ks::Receipt &receipt, const ks::ReceiptSettings &settings);
    void finished(qint64 saleId, const std::optional<ks::Error> &error);

private:
    void done(const Receipt &receipt, const std::optional<Error> &error);

    Sender m_sender;
    QThread m_thread;
    QObject m_worker;
    QSet<qint64> m_unprinted;
};

} // namespace ks
