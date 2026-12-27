#include "app/mainwindow.h"

#include "app/backupscheduler.h"
#include "app/dialogs/confirm.h"
#include "app/dialogs/openshift.h"
#include "app/google/googlesheets.h"
#include "app/language.h"
#include "app/scanner.h"
#include "app/screens/cashier.h"
#include "app/screens/debts.h"
#include "app/screens/history.h"
#include "app/screens/items.h"
#include "app/screens/login.h"
#include "app/screens/reports.h"
#include "app/screens/settingsscreen.h"
#include "app/screens/setup.h"
#include "app/screens/shiftscreen.h"
#include "app/screens/stockscreen.h"
#include "app/ui/screen.h"
#include "app/ui/busynotice.h"
#include "app/ui/dialog.h"
#include "app/ui/toast.h"
#include "app/ui/welcome.h"

#include <QApplication>
#include <QCloseEvent>
#include <QDialog>
#include <QHBoxLayout>
#include <QStackedWidget>

using namespace Qt::StringLiterals;

namespace ks {

namespace {
constexpr int kIdleOwnerMs = 10 * 60 * 1000;
}

MainWindow::MainWindow(AppContext &context, QWidget *parent)
    : QWidget(parent), m_context(context), m_pages(new QStackedWidget(this)), m_login(new LoginScreen(context)),
      m_work(new QWidget), m_rail(new Rail(m_work)), m_scanner(new ScannerFilter(this)), m_stack(new QStackedWidget(m_work))
{
    setMinimumSize(1280, 640); // 1280x720 dikurangi taskbar
    auto *outer = new QHBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);
    outer->addWidget(m_pages);
    m_pages->addWidget(m_login);
    m_pages->addWidget(m_work);
    connect(m_login, &LoginScreen::loggedIn, this, &MainWindow::enter);

    auto *layout = new QHBoxLayout(m_work);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_rail);
    layout->addWidget(m_stack, 1);
    for (const auto page : {Page::Cashier, Page::History, Page::Debts, Page::Items, Page::Stock, Page::Reports, Page::Settings, Page::Shift}) {
        Screen *screen = nullptr;
        if (page == Page::Cashier) {
            auto *cashier = new CashierScreen(m_context, m_stack);
            connect(cashier, &CashierScreen::addItemRequested, this, [this](const QString &barcode) {
                go(Page::Items);
                if (m_page == Page::Items)
                    static_cast<ItemsScreen *>(this->screen(Page::Items))->startNew(barcode);
            });
            connect(&m_context.printer(), &ReceiptPrinter::finished, cashier, [this, cashier](qint64 id, const std::optional<Error> &error) {
                if (id == 0 || !error || !m_context.isOpen() || error->code == ErrorCode::PrinterNotSet || cashier->showsSale(id))
                    return;
                if (m_page == Page::History)
                    toast(this, errorText(*error));
                else if (const auto receipt = m_context.sales().receipt(id))
                    toast(this, tr("Struk %1 belum tercetak. Cetak ulang lewat Riwayat.").arg(receiptNumber(receipt->number)));
            });
            screen = cashier;
        } else if (page == Page::History) {
            screen = new HistoryScreen(m_context, m_stack);
        } else if (page == Page::Debts) {
            screen = new DebtsScreen(m_context, m_stack);
        } else if (page == Page::Items) {
            screen = new ItemsScreen(m_context, m_stack);
        } else if (page == Page::Stock) {
            screen = new StockScreen(m_context, m_stack);
        } else if (page == Page::Reports) {
            screen = new ReportsScreen(m_context, m_stack);
        } else if (page == Page::Shift) {
            screen = new ShiftScreen(m_context, m_stack);
        } else {
            auto *settings = new SettingsScreen(m_context, m_stack);
            connect(settings, &SettingsScreen::shopChanged, this, &MainWindow::retranslate);
            connect(settings, &SettingsScreen::restored, this, [this] {
                dataReplaced();
                toast(this, tr("Data sudah dipulihkan. Masuk dengan PIN di cadangan itu."));
            });
            screen = settings;
        }
        connect(screen, &Screen::stockChanged, this, &MainWindow::updateBadge);
        m_stack->addWidget(screen);
        m_screens << std::pair<Page, Screen *>(page, screen);
    }
    connect(m_rail, &Rail::picked, this, &MainWindow::go);
    connect(m_rail, &Rail::userClicked, this, [this] {
        if (canLeave())
            lock();
    });
    connect(&m_context.printer(), &ReceiptPrinter::slipFinished, this, [this](const std::optional<Error> &error) {
        if (error && m_context.isOpen())
            toast(this, errorText(*error) + u' ' + tr("Slipnya bisa dicetak lagi lewat Tutup kasir, bagian Sebelumnya."));
    });
    connect(&m_context.scheduler(), &BackupScheduler::notice, this, &MainWindow::tellBackupProblem);
    connect(&m_context.google(), &GoogleSheets::ownerNeeded, this, &MainWindow::tellGoogleProblem);
    // Windows sedang dimatikan, jangan menampilkan pertanyaan
    connect(qApp, &QCoreApplication::aboutToQuit, this, [this] { m_quitting = true; });
    m_idle.setSingleShot(true);
    m_idle.setInterval(kIdleOwnerMs);
    connect(&m_idle, &QTimer::timeout, this, &MainWindow::lockIdleOwner);
    qApp->installEventFilter(this);
    m_scanner->setTypingTarget([this] { return screen(m_page)->typingTarget(); });
    connect(m_scanner, &ScannerFilter::scanned, this, [this](const QString &code) {
        if (screen(m_page)->acceptsScan())
            screen(m_page)->scan(code);
        else
            toast(this, tr("Scan barang hanya di layar Kasir, Barang, dan Stok."));
    });
    retranslate();
}

QList<Page> MainWindow::allowedPages() const
{
    if (m_context.isOwner())
        return {Page::Cashier, Page::History, Page::Debts, Page::Items, Page::Stock, Page::Reports, Page::Settings, Page::Shift};
    return {Page::Cashier, Page::History, Page::Debts, Page::Shift};
}

Screen *MainWindow::screen(Page page) const
{
    for (const auto &[other, screen] : m_screens) {
        if (other == page)
            return screen;
    }
    return nullptr;
}

void MainWindow::start()
{
    new Welcome(this);
    if (m_context.auth().hasOwner()) {
        lock();
        return;
    }
    m_setup = new SetupScreen(m_context);
    m_pages->addWidget(m_setup);
    m_pages->setCurrentWidget(m_setup);
    connect(m_setup, &SetupScreen::finished, this, [this](const User &owner) {
        enter(owner);
        toast(this, tr("Toko siap. Tambah barang pertamamu lewat menu Barang."));
    });
    connect(m_setup, &SetupScreen::restored, this, &MainWindow::dataReplaced);
}

void MainWindow::enter(const User &user)
{
    m_context.user = user;
    m_remind = true;
    if (m_setup)
        std::exchange(m_setup, nullptr)->deleteLater();
    m_pages->setCurrentWidget(m_work);
    m_rail->setPages(allowedPages());
    retranslate();
    if (std::exchange(m_unfinished, std::nullopt) == user.id) {
        m_scanner->setActive(true);
        m_rail->setCurrent(m_page);
        updateBadge();
        if (auto *last = screen(m_page)->focusWidget())
            last->setFocus();
        toast(this, tr("Isian yang belum disimpan masih ada."));
    } else {
        open(Page::Cashier);
    }
    m_idle.start();
    if (m_context.scheduler().problem())
        tellBackupProblem();
    else
        tellGoogleProblem();
}

void MainWindow::tellBackupProblem()
{
    const auto &problem = m_context.scheduler().problem();
    if (problem && m_context.isOwner())
        toast(this, errorText(*problem));
}

void MainWindow::tellGoogleProblem()
{
    if (m_context.isOwner() && m_context.google().needsOwner())
        toast(this, tr("Laporan belum terkirim ke Google Sheets. Cek di Pengaturan."));
}

void MainWindow::setIdleLimit(int ms)
{
    m_idle.setInterval(ms);
}

bool MainWindow::eventFilter(QObject *object, QEvent *event)
{
    switch (event->type()) {
    case QEvent::KeyPress:
    case QEvent::MouseButtonPress:
    case QEvent::MouseMove:
    case QEvent::Wheel:
    case QEvent::TouchBegin:
        if (m_context.isOwner())
            m_idle.start();
        break;
    default:
        break;
    }
    return QWidget::eventFilter(object, event);
}

void MainWindow::lockIdleOwner()
{
    if (!m_context.isOwner())
        return;
    m_locking = true;
    while (auto *dialog = qobject_cast<QDialog *>(QApplication::activeModalWidget())) {
        dialog->reject();
        if (QApplication::activeModalWidget() == dialog) {
            m_locking = false;
            m_idle.start();
            return;
        }
    }
    if (screen(m_page)->isDirty())
        m_unfinished = m_context.user->id;
    QMetaObject::invokeMethod(this, &MainWindow::lock, Qt::QueuedConnection);
}

bool MainWindow::canLeave() const
{
    return !m_context.user || screen(m_page)->canLeave();
}

void MainWindow::go(Page page)
{
    if (m_context.user && allowedPages().contains(page) && canLeave())
        open(page);
    m_rail->setCurrent(m_page);
}

void MainWindow::open(Page page)
{
    m_page = page;
    auto *target = screen(page);
    target->refresh();
    m_stack->setCurrentWidget(target);
    m_scanner->setActive(true); // berlaku di semua layar, supaya Enter dari scanner tidak menekan tombol
    m_rail->setCurrent(page);
    updateBadge();
    if (page == Page::Cashier)
        QMetaObject::invokeMethod(this, &MainWindow::askOpening, Qt::QueuedConnection);
}

void MainWindow::askOpening()
{
    if (!m_context.user || m_page != Page::Cashier || QApplication::activeModalWidget())
        return;
    auto &shifts = m_context.shifts();
    if (const auto shift = shifts.current()) {
        const auto today = m_context.clock().now().date(), opened = shift->openedAt.date();
        if (std::exchange(m_remind, false) && opened < today
            && confirm(this, tr("Kasir belum ditutup"),
                       tr("Kasir yang dibuka %1 belum ditutup. Kalau mau, hitung dulu uangnya sebelum mulai lagi.").arg(uiDayMonth(opened, today)),
                       tr("Tutup kasir sekarang")))
            go(Page::Shift);
        return;
    }
    if (!shifts.wantsOpening() || m_context.catalog().frequent(1).isEmpty())
        return;
    if (!openShiftDialog(this, m_context) && !m_locking && !m_quitting)
        (void)shifts.skipOpening();
}

void MainWindow::updateBadge()
{
    m_rail->setBadge(Page::Items, m_context.isOwner() ? m_context.catalog().lowCount() : 0);
}

void MainWindow::dataReplaced()
{
    static_cast<CashierScreen *>(screen(Page::Cashier))->forgetCart();
    if (auto *language = LanguageManager::instance(); language && !m_context.settings().language().isEmpty())
        language->set(m_context.settings().language());
    lock();
}

void MainWindow::lock()
{
    m_locking = false;
    m_scanner->setActive(false);
    m_context.user.reset();
    if (m_setup)
        std::exchange(m_setup, nullptr)->deleteLater();
    m_login->refresh();
    m_pages->setCurrentWidget(m_login);
    retranslate();
}

void MainWindow::retranslate()
{
    const auto name = m_context.settings().shop().name;
    setWindowTitle(name.isEmpty() ? u"Kasir Stok"_s : u"Kasir Stok, "_s + name);
    m_rail->retranslate();
    if (m_context.user)
        m_rail->setUser(m_context.user->name, m_context.isOwner() ? tr("Pemilik") : tr("Kasir", "peran"));
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (!m_quitting && !canLeave()) {
        event->ignore();
        return;
    }
    if (!m_quitting) {
        if (auto &exporter = m_context.exporter(); exporter.busy())
            BusyNotice(this, tr("Sedang menyimpan file")).waitWhile([&exporter] { return exporter.busy(); });
        sendBeforeClosing();
        backupBeforeClosing();
    }
    QWidget::closeEvent(event);
}

void MainWindow::sendBeforeClosing()
{
    auto &google = m_context.google();
    google.sendBeforeClosing();
    const QDeadlineTimer limit(google.closingLimit());
    if (google.isBusy())
        BusyNotice(this, google.isUpdating() ? tr("Mengirim laporan ke Google Sheets") : tr("Keluar dari Google")).waitWhile([&] { return google.isBusy() && !limit.hasExpired(); });
}

// flashdisk sering langsung dicabut begitu jendelanya hilang
void MainWindow::backupBeforeClosing()
{
    auto &scheduler = m_context.scheduler();
    const auto busy = [&] { return scheduler.isRunning(); };
    while (scheduler.isRunning() || scheduler.wantsLastBackup()) {
        BusyNotice notice(this, tr("Sedang mencadangkan data toko"),
                          m_context.settings().backup().extraFolder.isEmpty() ? QString() : tr("Flashdisknya jangan dicabut dulu."));
        notice.waitWhile(busy);
        if (!scheduler.wantsLastBackup())
            break;
        scheduler.run();
        notice.waitWhile(busy);
        if (!scheduler.problem())
            break;
        Dialog dialog(this, tr("Cadangan terakhir belum lengkap"));
        dialog.addText(errorText(*scheduler.problem()));
        dialog.addAction(tr("Coba lagi"))->setObjectName(u"closing.retry"_s);
        dialog.back()->setLabel(tr("Tutup aplikasi"));
        if (dialog.exec() != QDialog::Accepted)
            break;
    }
    scheduler.closed();
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange) {
        retranslate();
        m_login->retranslate();
        if (m_setup)
            m_setup->retranslate();
        for (const auto &[page, screen] : m_screens)
            screen->retranslate();
    }
    QWidget::changeEvent(event);
}

} // namespace ks
