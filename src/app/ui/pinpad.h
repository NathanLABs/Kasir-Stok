#pragma once

#include "app/scanner.h"

#include <QWidget>

namespace ks {

class Button;

class PinPad : public QWidget
{
    Q_OBJECT
public:
    explicit PinPad(QWidget *parent = nullptr);

    int length() const { return int(m_pin.size()); }
    void clear();
    void retranslate();

signals:
    void submitted(const QString &pin);
    void edited();
    void scanned(); // ternyata scanner, angkanya dibuang

protected:
    bool event(QEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void push(QChar digit);
    void erase();
    void submit();
    void changed();
    bool endsScan(const QKeyEvent *event);

    QString m_pin;
    ScanDetector m_detector;
    Button *m_enter;
    Button *m_erase;
};

} // namespace ks
