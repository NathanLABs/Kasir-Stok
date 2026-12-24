#pragma once

#include "app/receipt/receiptpainter.h"

#include <QWidget>

namespace ks {

// Pratinjau struk di atas kertas putih, seukuran aslinya di layar.
class ReceiptView : public QWidget
{
    Q_OBJECT
public:
    explicit ReceiptView(QWidget *parent = nullptr);

    void setReceipt(const Receipt &receipt, int paperMm);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    std::optional<ReceiptPainter> m_painter;
};

} // namespace ks
