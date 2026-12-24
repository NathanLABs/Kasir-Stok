#pragma once

#include "core/sales.h"

#include <QObject>
#include <QSet>
#include <QThread>

#include <functional>

namespace ks {

class ReceiptPainter;

// Antrean cetak di belakang layar, satu per satu. Tidak pernah menahan penjualan.
class ReceiptPrinter : public QObject
{
    Q_OBJECT
public:
    using Sender = std::function<std::optional<Error>(const ReceiptPainter &receipt, const QString &printerName)>;

    explicit ReceiptPrinter(QObject *parent = nullptr);
    ~ReceiptPrinter() override; // menunggu sampai antreannya terkirim

    void setSender(Sender sender); // pengganti Windows, untuk tes
    void print(const Receipt &receipt, const ReceiptSettings &settings);

    // Struk yang diketahui belum pernah keluar. Cetakan berikutnya bukan Salinan.
    bool isUnprinted(qint64 saleId) const { return m_unprinted.contains(saleId); }
    void markUnprinted(qint64 saleId) { m_unprinted.insert(saleId); }

signals:
    void sending(const ks::Receipt &receipt, const ks::ReceiptSettings &settings);
    void finished(qint64 saleId, const std::optional<ks::Error> &error);

private:
    void done(const Receipt &receipt, const std::optional<Error> &error);

    Sender m_sender;
    QThread m_thread;
    QObject m_worker; // tinggal di m_thread
    QSet<qint64> m_unprinted;
};

} // namespace ks
