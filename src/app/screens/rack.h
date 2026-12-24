#pragma once

#include "core/catalog.h"

#include <QAbstractScrollArea>
#include <QHash>

namespace ks {

// Rak barang: kotak berwarna menurut kategori. Jumlah kolomnya menyesuaikan lebar layar.
class RackView : public QAbstractScrollArea
{
    Q_OBJECT
public:
    explicit RackView(QWidget *parent = nullptr);

    void setCategoryColors(const QHash<qint64, int> &colors) { m_colors = colors; }
    void setItems(const QList<Item> &items);
    const QList<Item> &items() const { return m_items; }
    void setCartQty(const QHash<qint64, Milli> &quantities); // lencana di pojok kotak
    int columns() const;
    QRect tileRect(qint64 itemId) const; // di dalam viewport, kosong kalau tidak ada

signals:
    void picked(qint64 itemId);

protected:
    void paintEvent(QPaintEvent *event) override;
    void resizeEvent(QResizeEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseReleaseEvent(QMouseEvent *event) override;
    void mouseDoubleClickEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    QSize tileSize() const;
    QRect rectAt(int index) const;
    int indexAt(const QPoint &point) const;
    void paintTile(QPainter &p, const QRect &rect, const Item &item, int index) const;
    void setCurrent(int index);
    void updateScrollBar();

    QList<Item> m_items;
    QHash<qint64, int> m_colors;
    QHash<qint64, Milli> m_inCart;
    int m_hover = -1;
    int m_pressed = -1;
    int m_current = 0;
};

} // namespace ks
