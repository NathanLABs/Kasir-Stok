#pragma once

#include "core/sales.h"

#include <QFrame>

class QLabel;
class QScrollArea;
class QVBoxLayout;

namespace ks {

class Button;

// Lembar kanan layar Kasir: isi keranjang, diskon, dan total.
class CartPanel : public QFrame
{
    Q_OBJECT
public:
    explicit CartPanel(QWidget *parent = nullptr);

    // last: baris yang disorot dan digulir sampai terlihat, -1 kalau tidak ada
    void show(const PricedCart &cart, int last, int heldCount);
    void retranslate();
    using QFrame::show;

signals:
    void payRequested();
    void holdRequested();
    void heldRequested();
    void discountRequested();
    void stepped(int line, int direction); // tombol tambah (+1) atau kurang (-1)
    void qtyRequested(int line);

private:
    PricedCart m_cart;
    int m_last = -1;
    int m_held = 0;
    QLabel *m_title;
    Button *m_hold;
    Button *m_heldButton;
    QWidget *m_list;
    QVBoxLayout *m_listLayout;
    QScrollArea *m_scroll;
    QList<class CartRow *> m_rows;
    QWidget *m_empty;
    QLabel *m_emptyTitle;
    QLabel *m_emptyText;
    QWidget *m_discountRow;
    Button *m_discount;
    QLabel *m_discountValue;
    QLabel *m_totalLabel;
    QLabel *m_total;
    Button *m_pay;
};

} // namespace ks
