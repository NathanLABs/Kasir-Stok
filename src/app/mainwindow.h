#pragma once

#include "app/appcontext.h"
#include "app/ui/rail.h"

class QStackedWidget;

namespace ks {

class LoginScreen;
class ScannerFilter;
class Screen;
class SetupScreen;

class MainWindow : public QWidget
{
    Q_OBJECT
public:
    explicit MainWindow(AppContext &context, QWidget *parent = nullptr);

    void start();                 // pengaturan awal kalau tokonya baru, selain itu layar PIN
    void enter(const User &user); // setelah PIN benar
    void go(Page page);           // diabaikan kalau pengguna tidak boleh membukanya
    void lock();                  // kembali ke layar PIN
    Page current() const { return m_page; }
    Screen *screen(Page page) const;

protected:
    void changeEvent(QEvent *event) override;

private:
    QList<Page> allowedPages() const;
    void retranslate();

    AppContext &m_context;
    QStackedWidget *m_pages; // pengaturan awal, login, atau ruang kerja
    SetupScreen *m_setup = nullptr;
    LoginScreen *m_login;
    QWidget *m_work;
    Rail *m_rail;
    ScannerFilter *m_scanner;
    QStackedWidget *m_stack;
    QList<std::pair<Page, Screen *>> m_screens;
    Page m_page = Page::Cashier;
};

} // namespace ks
