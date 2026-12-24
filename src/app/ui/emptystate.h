#pragma once

#include <QWidget>

class QLabel;

namespace ks {

class Button;

// Pengganti daftar yang masih kosong: keadaannya, lalu apa yang bisa dilakukan.
class EmptyState : public QWidget
{
    Q_OBJECT
public:
    explicit EmptyState(QWidget *parent = nullptr);

    void setContent(const QString &title, const QString &text, const QString &action = {}); // action kosong: tanpa tombol

signals:
    void actionClicked();

private:
    QLabel *m_title;
    QLabel *m_text;
    Button *m_action;
};

} // namespace ks
