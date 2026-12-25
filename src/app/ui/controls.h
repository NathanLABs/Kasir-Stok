#pragma once

#include "core/quantity.h"

#include <QButtonGroup>
#include <QComboBox>
#include <QFrame>
#include <QLabel>
#include <QLineEdit>
#include <QPushButton>
#include <QScrollArea>

namespace ks {

// Tombol dengan bentuk dari mockup. Menggambar teksnya sendiri, sehingga "&" di nama barang tampil
// apa adanya, dan bisa membawa tanda pintasan seperti [F12].
class Button : public QPushButton
{
    Q_OBJECT
public:
    enum class Kind { Plain, White, Main, Danger, DangerWhite, DangerFill, Go, Chip, SmallChip, Segment, QuietSegment, Quick, Step, Number, Link, Nav };

    explicit Button(const QString &label = {}, QWidget *parent = nullptr, Kind kind = Kind::Plain);

    QString label() const { return m_label; }
    void setLabel(const QString &label);
    QString keyHint() const { return m_keyHint; }
    void setKeyHint(const QString &hint);
    void setKind(Kind kind);
    void setChipColor(const QColor &color);
    void setLocked(bool locked); // tanda gembok: perlu PIN Pemilik
    bool isElided() const;       // tulisannya tidak muat

    QSize sizeHint() const override;
    QSize minimumSizeHint() const override { return sizeHint(); }

protected:
    void paintEvent(QPaintEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;

private:
    int textRoom() const;

    Kind m_kind;
    QString m_label;
    QString m_keyHint;
    QColor m_chip;
    bool m_locked = false;
};

// Isian uang yang menulis titik ribuan sendiri.
class MoneyEdit : public QLineEdit
{
    Q_OBJECT
public:
    explicit MoneyEdit(QWidget *parent = nullptr);

    Rupiah value() const; // 0 kalau kosong
    bool isBlank() const { return text().isEmpty(); }
    void setValue(Rupiah value);

protected:
    void keyPressEvent(QKeyEvent *event) override; // selain angka diabaikan, supaya tidak menghapus yang tersorot

private:
    void reformat();
};

// Isian banyaknya barang. Titik dan koma sama-sama koma desimal untuk Timbangan dan Takaran.
class QtyEdit : public QLineEdit
{
    Q_OBJECT
public:
    explicit QtyEdit(QWidget *parent = nullptr);

    void setKind(SellKind kind) { m_kind = kind; }
    void setZeroAllowed(bool allowed) { m_zeroAllowed = allowed; }
    std::optional<Milli> value() const { return parseQty(text(), m_kind, m_zeroAllowed); }
    void setValue(Milli value);

private:
    SellKind m_kind = SellKind::Count;
    bool m_zeroAllowed = false;
};

// Daftar pilihan yang tidak berubah karena roda mouse, supaya menggulir formulir tidak mengganti isinya.
class ComboBox : public QComboBox
{
    Q_OBJECT
public:
    explicit ComboBox(QWidget *parent = nullptr);

protected:
    void wheelEvent(QWheelEvent *event) override;
};

// Isian PIN: hanya angka, paling banyak enam, dan tidak pernah terlihat.
class PinEdit : public QLineEdit
{
    Q_OBJECT
public:
    explicit PinEdit(QWidget *parent = nullptr);
};

// Tombol besar berisi judul dan penjelasan, untuk memilih satu dari beberapa jalan.
class ChoiceButton : public Button
{
    Q_OBJECT
public:
    ChoiceButton(const QString &title, const QString &description, QWidget *parent = nullptr);
    void setTexts(const QString &title, const QString &description);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_description;
};

// Pilihan berjajar, satu yang aktif. Bisa dipindah dengan tombol panah.
class Segmented : public QWidget
{
    Q_OBJECT
public:
    enum class Look { Bold, Quiet }; // Quiet: kecil, dan pilihan aktifnya putih
    explicit Segmented(QWidget *parent = nullptr, Look look = Look::Bold);

    void setOptions(const QStringList &labels); // pilihan aktif dipertahankan
    int current() const;
    void setCurrent(int index); // tanpa sinyal
    Button *button(int index) const;
    int count() const { return int(m_buttons.size()); }

signals:
    void changed(int index); // hanya karena pengguna, dan hanya kalau pilihannya berganti
    void clicked();          // diklik, walau pilihannya tetap; tidak dikirim untuk tombol panah

protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void pick(int index);

    Look m_look;
    QList<Button *> m_buttons;
    int m_current = 0;
};

// Tanda pintasan kecil, misalnya [F2].
class KeyCap : public QWidget
{
public:
    explicit KeyCap(const QString &key, QWidget *parent = nullptr);
    QSize sizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_key;
};

// Bingkai untuk isian yang ditemani ikon atau label. Garisnya menebal saat isiannya aktif.
class InputFrame : public QFrame
{
    Q_OBJECT
public:
    enum class Border { Normal, Strong };
    InputFrame(QLineEdit *edit, Border border, QWidget *parent = nullptr);
    QLineEdit *edit() const { return m_edit; }

protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    QLineEdit *m_edit;
    Border m_border;
};

// Kolom cari dengan ikon dan tanda pintasan.
class SearchField : public InputFrame
{
    Q_OBJECT
public:
    enum class Look { Scan, Small };
    SearchField(Look look, const QString &keyHint = {}, QWidget *parent = nullptr);
};

// Angka besar yang mengecil sendiri kalau ruangnya tidak cukup.
class FitLabel : public QLabel
{
    Q_OBJECT
public:
    FitLabel(int pixels, int weight, QWidget *parent = nullptr);
    int fittedPixels() const;
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_pixels;
    int m_weight;
};

// Label di atas isian, dengan tempat untuk pesan kesalahan di bawahnya.
class Field : public QWidget
{
    Q_OBJECT
public:
    Field(const QString &label, QWidget *editor, QWidget *parent = nullptr);
    void setLabel(const QString &label);
    void setError(const QString &text); // kosong: hapus
    QString error() const;

private:
    QLabel *m_label;
    QLabel *m_error;
    QWidget *m_editor;
};

// Teks biasa. role: title, heading, caption, soft, note, strong, error (lihat theme.cpp).
// Isinya selalu ditampilkan apa adanya, tidak pernah sebagai HTML.
QLabel *makeLabel(const QString &text, const char *role = nullptr, QWidget *parent = nullptr);
QFrame *makePanel(const char *panel, QWidget *parent = nullptr);
void setPanel(QFrame *frame, const char *panel); // ganti warnanya

// Lokasi folder dengan tempat ganti baris yang tidak terlihat setelah setiap garis miring.
QString breakablePath(const QString &path);

// Daftar yang bisa digulir ke bawah, berlatar apa pun yang ada di belakangnya.
QScrollArea *makeScroll(QWidget *content = nullptr, QWidget *parent = nullptr);
void reveal(QWidget *widget); // gulir sampai isian ini terlihat utuh, kalau ada di dalam penggulung
void setScrollContent(QScrollArea *area, QWidget *content);

} // namespace ks
