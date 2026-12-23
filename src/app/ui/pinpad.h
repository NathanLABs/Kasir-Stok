#pragma once

#include <QWidget>

namespace ks {

class Button;

// Papan angka untuk PIN. Menerima klik dan keyboard, dan tidak pernah menampilkan angkanya.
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

protected:
    void keyPressEvent(QKeyEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void changeEvent(QEvent *event) override;

private:
    void push(QChar digit);
    void erase();
    void submit();
    void changed();

    QString m_pin;
    Button *m_enter;
    Button *m_erase;
};

} // namespace ks
