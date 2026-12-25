#pragma once

#include <QWidget>

class QVBoxLayout;

namespace ks {

enum class Page { Cashier, History, Debts, Items, Stock, Reports, Settings, Shift };

class RailButton;

// Menu kiri dengan pola enamel blirik. Hanya menampilkan halaman yang boleh dibuka pengguna.
class Rail : public QWidget
{
    Q_OBJECT
public:
    explicit Rail(QWidget *parent = nullptr);

    void setPages(const QList<Page> &pages);
    void setCurrent(Page page);
    void setBadge(Page page, int count); // 0: tanpa angka
    int badge(Page page) const;
    void setUser(const QString &name, const QString &role);
    QStringList labels() const;
    void retranslate();

signals:
    void picked(ks::Page page);
    void userClicked();

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QVBoxLayout *m_layout;
    QList<std::pair<Page, RailButton *>> m_buttons;
    class RailUser *m_user;
};

} // namespace ks
