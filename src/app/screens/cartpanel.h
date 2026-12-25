#pragma once

#include "core/sales.h"

#include <QFrame>

class QLabel;
class QScrollArea;
class QVBoxLayout;

namespace ks {

class Button;

class CartPanel : public QFrame
{
    Q_OBJECT
public:
    explicit CartPanel(QWidget *parent = nullptr);

    void show(const PricedCart &cart, int last, int heldCount);
    void retranslate();
    using QFrame::show;

signals:
    void payRequested();
    void holdRequested();
    void heldRequested();
    void discountRequested();
    void stepped(int line, int direction);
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
