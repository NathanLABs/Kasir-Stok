#pragma once

#include <QWidget>

#include <functional>

class QLabel;

namespace ks {

class BusyNotice : public QWidget
{
    Q_OBJECT
public:
    BusyNotice(QWidget *window, const QString &title, const QString &text = {});

    void waitWhile(const std::function<bool()> &busy);

protected:
    void paintEvent(QPaintEvent *event) override;
};

} // namespace ks
