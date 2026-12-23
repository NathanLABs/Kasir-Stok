#pragma once

#include "app/appcontext.h"
#include "app/ui/rail.h"

class QStackedWidget;

namespace ks {

class Screen;

class MainWindow : public QWidget
{
    Q_OBJECT
public:
    explicit MainWindow(AppContext &context, QWidget *parent = nullptr);

    void enter(const User &user); // setelah PIN benar
    void go(Page page);           // diabaikan kalau pengguna tidak boleh membukanya
    void lock();                  // kembali ke layar PIN
    Page current() const { return m_page; }
    Screen *screen(Page page) const;

signals:
    void locked();

protected:
    void changeEvent(QEvent *event) override;

private:
    QList<Page> allowedPages() const;
    void retranslate();

    AppContext &m_context;
    Rail *m_rail;
    QStackedWidget *m_stack;
    QList<std::pair<Page, Screen *>> m_screens;
    Page m_page = Page::Cashier;
};

} // namespace ks
