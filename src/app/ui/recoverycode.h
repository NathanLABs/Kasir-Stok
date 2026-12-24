#pragma once

#include <QWidget>

class QCheckBox;
class QLabel;

namespace ks {

// Kode pemulihan yang ditampilkan sekali, dengan centang bahwa kodenya sudah dicatat.
class RecoveryCode : public QWidget
{
    Q_OBJECT
public:
    // names: awalan nama objek, misalnya "setup." menghasilkan setup.code dan setup.codeNoted
    RecoveryCode(const QString &codeName, const QString &notedName, QWidget *parent = nullptr);

    void setCode(const QString &code);
    bool noted() const;
    void retranslate();

signals:
    void notedChanged(bool noted);

private:
    QLabel *m_explain;
    QLabel *m_code;
    QCheckBox *m_noted;
};

// Dialog untuk kode yang baru dibuat. Tidak bisa ditutup sebelum dicentang.
void showNewRecoveryCode(QWidget *parent, const QString &code);

} // namespace ks
