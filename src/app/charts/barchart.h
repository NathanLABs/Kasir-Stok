#pragma once

#include "core/money.h"

#include <QWidget>

namespace ks {

struct Bar
{
    QString label;
    QString fullLabel;
    Rupiah value = 0;
    QString note;
};

class BarChart : public QWidget
{
    Q_OBJECT
public:
    explicit BarChart(QWidget *parent = nullptr);

    void setBars(const QList<Bar> &bars);
    int highlighted() const { return m_highlight; }
    QRect barRect(int index) const;
    static QList<Rupiah> ticks(Rupiah lowest, Rupiah highest);

    QSize sizeHint() const override { return {520, 240}; }
    QSize minimumSizeHint() const override { return {320, 150}; }

protected:
    void paintEvent(QPaintEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void focusOutEvent(QFocusEvent *event) override;

private:
    QRect area() const;
    QRect slot(int index) const;
    int yOf(Rupiah value) const;
    void highlight(int index);
    void paintLabels(QPainter &painter) const;
    void paintTip(QPainter &painter) const;

    QList<Bar> m_bars;
    QList<Rupiah> m_ticks{0};
    Rupiah m_low = 0;
    Rupiah m_high = 1;
    int m_highlight = -1;
};

} // namespace ks
