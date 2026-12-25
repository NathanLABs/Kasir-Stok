#pragma once

#include "app/ui/controls.h"

#include <QDialog>
#include <QPointer>

class QHBoxLayout;
class QVBoxLayout;

namespace ks {

// Dialog putih bersudut besar di atas latar yang digelapkan. Tombol penutupnya selalu "Kembali",
// karena "Batal" mudah tertukar dengan Batalkan transaksi.
class Dialog : public QDialog
{
    Q_OBJECT
public:
    Dialog(QWidget *parent, const QString &title);
    ~Dialog() override;

    void setTitle(const QString &title);
    void setContentWidth(int width);
    void addText(const QString &text);
    void addWidget(QWidget *widget);
    void addLayout(QLayout *layout);
    // Tombol utama, dijalankan juga oleh Enter; DangerFill hanya dari isian yang diketik. Bawaannya menutup dialog dengan
    // hasil "diterima".
    Button *addAction(const QString &label, Button::Kind kind = Button::Kind::Main);
    Button *addChoice(const QString &label, Button::Kind kind); // pilihan lain di antara tombol utama dan Kembali
    Button *back() const { return m_back; }
    void preferBack() { m_risky = true; } // Enter berarti kembali, untuk peringatan yang tidak boleh terlewat
    void setError(const QString &text);
    QString error() const;
    void done(int result) override;

protected:
    virtual void submit() { accept(); }
    bool event(QEvent *event) override;
    void paintEvent(QPaintEvent *event) override;
    void showEvent(QShowEvent *event) override;
    void hideEvent(QHideEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    void trySubmit();
    void fit(); // tinggi menurut isi, dan tetap di tengah jendela

    QLabel *m_title;
    QVBoxLayout *m_content;
    QHBoxLayout *m_actions;
    QLabel *m_error;
    Button *m_action = nullptr;
    bool m_risky = false; // tombol utamanya membuang atau membatalkan sesuatu
    Button *m_back;
    QPointer<QWidget> m_scrim;
    QPointer<QWidget> m_opener; // yang memegang fokus sebelum dialog dibuka
};

} // namespace ks
