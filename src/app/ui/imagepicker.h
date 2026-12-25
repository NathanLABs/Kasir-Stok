#pragma once

#include <QByteArray>
#include <QWidget>

class QLabel;

namespace ks {

class Button;

class ImagePicker : public QWidget
{
    Q_OBJECT
public:
    explicit ImagePicker(const QString &title, QWidget *parent = nullptr);

    QByteArray image() const { return m_png; }
    void setImage(const QByteArray &png);
    bool load(const QString &file);
    void setTitle(const QString &title);
    void retranslate();

signals:
    void changed();

private:
    void choose();
    void show(const QString &error);

    QByteArray m_png;
    QLabel *m_title;
    QLabel *m_preview;
    QLabel *m_error;
    Button *m_choose;
    Button *m_remove;
};

} // namespace ks
