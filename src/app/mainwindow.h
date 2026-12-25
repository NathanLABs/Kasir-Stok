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

    void start();                 // pengaturan awal kalau tokonya baru, selain itu layar PIN
    void enter(const User &user); // setelah PIN benar
    void go(Page page);           // diabaikan kalau pengguna tidak boleh membukanya, atau masih ada isian yang belum beres
    void lock();                  // kembali ke layar PIN
    Page current() const { return m_page; }
    Screen *screen(Page page) const;

    // Pemilik yang diam selama ini kembali ke layar PIN. Kasir tidak pernah terkunci sendiri.
    int idleLimit() const { return m_idle.interval(); }
    void setIdleLimit(int ms);

protected:
    void changeEvent(QEvent *event) override;
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    QList<Page> allowedPages() const;
    bool canLeave() const; // layar yang sedang tampil boleh ditinggalkan
    void open(Page page);
    void updateBadge();
    void lockIdleOwner();
    void tellBackupProblem();
    void backupBeforeClosing(); // selagi jendelanya masih terlihat
    void dataReplaced(); // seluruh datanya diganti isi cadangan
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
    QTimer m_idle;
    std::optional<qint64> m_unfinished; // Pemilik yang terkunci selagi isiannya belum disimpan
    bool m_quitting = false;            // Windows sedang dimatikan
};

} // namespace ks
