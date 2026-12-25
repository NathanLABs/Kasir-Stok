#pragma once

#include <QTimer>
#include <QWidget>

namespace ks {

class Welcome : public QWidget
{
    Q_OBJECT
public:
    static constexpr int kShowMs = 2800;

    explicit Welcome(QWidget *window);

    void setDuration(int ms);

protected:
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    QTimer m_timer;
};

} // namespace ks
