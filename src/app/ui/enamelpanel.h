#pragma once

#include <QWidget>

namespace ks {

class EnamelPanel : public QWidget
{
    Q_OBJECT
public:
    explicit EnamelPanel(QWidget *parent = nullptr);

    void setTitle(const QString &title, const QString &below = {});
    void setCredit(const QString &text);
    void setSteps(const QStringList &steps, int current);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_title;
    QString m_below;
    QString m_credit;
    QStringList m_steps;
    int m_current = 0;
};

} // namespace ks
