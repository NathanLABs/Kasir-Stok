#pragma once

#include <QWidget>

#include <functional>

class QLabel;

namespace ks {

// Pemberitahuan di tengah jendela selama aplikasi mengerjakan sesuatu yang tidak boleh diganggu. Tidak bisa ditutup.
class BusyNotice : public QWidget
{
    Q_OBJECT
public:
    BusyNotice(QWidget *window, const QString &title, const QString &text = {});

    // Tunggu sampai busy() salah. Klik dan ketikan diabaikan selama itu. Yang selesai dalam sekejap tidak sempat
    // menampilkan apa pun, supaya layarnya tidak berkedip.
    void waitWhile(const std::function<bool()> &busy);

protected:
    void paintEvent(QPaintEvent *event) override;
};

} // namespace ks
