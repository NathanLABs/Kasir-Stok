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
    void setLocked(bool locked);
    bool isElided() const;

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

class MoneyEdit : public QLineEdit
{
    Q_OBJECT
public:
    explicit MoneyEdit(QWidget *parent = nullptr);

    Rupiah value() const;
    bool isBlank() const { return text().isEmpty(); }
    void setValue(Rupiah value);

protected:
    void keyPressEvent(QKeyEvent *event) override;

private:
    void reformat();
};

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

// scroll mouse tidak mengganti pilihan
class ComboBox : public QComboBox
{
    Q_OBJECT
public:
    explicit ComboBox(QWidget *parent = nullptr);

protected:
    void wheelEvent(QWheelEvent *event) override;
};

class PinEdit : public QLineEdit
{
    Q_OBJECT
public:
    explicit PinEdit(QWidget *parent = nullptr);
};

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

class Segmented : public QWidget
{
    Q_OBJECT
public:
    enum class Look { Bold, Quiet };
    explicit Segmented(QWidget *parent = nullptr, Look look = Look::Bold);

    void setOptions(const QStringList &labels);
    int current() const;
    void setCurrent(int index);
    Button *button(int index) const;
    int count() const { return int(m_buttons.size()); }

signals:
    void changed(int index);
    void clicked();

protected:
    void paintEvent(QPaintEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void pick(int index);

    Look m_look;
    QList<Button *> m_buttons;
    int m_current = 0;
};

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

class SearchField : public InputFrame
{
    Q_OBJECT
public:
    enum class Look { Scan, Small };
    SearchField(Look look, const QString &keyHint = {}, QWidget *parent = nullptr);
};

class FitLabel : public QLabel
{
    Q_OBJECT
public:
    FitLabel(int pixels, int weight, QWidget *parent = nullptr);
    int fittedPixels() const;
    void setAlarm(bool alarm);
    QSize sizeHint() const override;
    QSize minimumSizeHint() const override;

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    int m_pixels;
    int m_weight;
    bool m_alarm = false;
};

class Field : public QWidget
{
    Q_OBJECT
public:
    Field(const QString &label, QWidget *editor, QWidget *parent = nullptr);
    void setLabel(const QString &label);
    void setError(const QString &text);
    QString error() const;

private:
    QLabel *m_label;
    QLabel *m_error;
    QWidget *m_editor;
};

QLabel *makeLabel(const QString &text, const char *role = nullptr, QWidget *parent = nullptr);
QFrame *makePanel(const char *panel, QWidget *parent = nullptr);
void setPanel(QFrame *frame, const char *panel);

QString breakablePath(const QString &path);

QScrollArea *makeScroll(QWidget *content = nullptr, QWidget *parent = nullptr);
void reveal(QWidget *widget);
void setScrollContent(QScrollArea *area, QWidget *content);

} // namespace ks
