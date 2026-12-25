#pragma once

#include <QWidget>

class QCheckBox;
class QLabel;

namespace ks {

class RecoveryCode : public QWidget
{
    Q_OBJECT
public:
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

void showNewRecoveryCode(QWidget *parent, const QString &code);

} // namespace ks
