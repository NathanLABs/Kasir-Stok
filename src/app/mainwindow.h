#pragma once

#include "app/appcontext.h"
#include "app/ui/rail.h"

#include <QTimer>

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

    void start();
    void enter(const User &user);
    void go(Page page);
    void lock();
    Page current() const { return m_page; }
    Screen *screen(Page page) const;

    // hanya Pemilik yang dikunci otomatis
    int idleLimit() const { return m_idle.interval(); }
    void setIdleLimit(int ms);

protected:
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    QList<Page> allowedPages() const;
    bool canLeave() const;
    void open(Page page);
    void updateBadge();
    void askOpening();
    void lockIdleOwner();
    void tellBackupProblem();
    void tellGoogleProblem();
    void sendBeforeClosing();
    void backupBeforeClosing();
    void dataReplaced();
    void retranslate();

    AppContext &m_context;
    QStackedWidget *m_pages;
    SetupScreen *m_setup = nullptr;
    LoginScreen *m_login;
    QWidget *m_work;
    Rail *m_rail;
    ScannerFilter *m_scanner;
    QStackedWidget *m_stack;
    QList<std::pair<Page, Screen *>> m_screens;
    Page m_page = Page::Cashier;
    QTimer m_idle;
    std::optional<qint64> m_unfinished;
    bool m_remind = false;
    bool m_locking = false;
    bool m_quitting = false;
};

} // namespace ks
