#pragma once

#include <QWidget>

namespace ks {

// Bidang hijau berpola enamel blirik, dengan judul besar dan daftar langkah.
class EnamelPanel : public QWidget
{
    Q_OBJECT
public:
    explicit EnamelPanel(QWidget *parent = nullptr);

    void setTitle(const QString &title, const QString &below = {});
    void setSteps(const QStringList &steps, int current); // kosong: tanpa langkah

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QString m_title;
    QString m_below;
    QStringList m_steps;
    int m_current = 0;
};

} // namespace ks
