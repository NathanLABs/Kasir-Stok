#include "app/mainwindow.h"

#include "app/scanner.h"
#include "app/screens/cashier.h"
#include "app/screens/history.h"
#include "app/screens/items.h"
#include "app/screens/login.h"
#include "app/screens/setup.h"
#include "app/screens/stockscreen.h"
#include "app/ui/screen.h"
#include "app/ui/toast.h"

#include <QCloseEvent>
#include <QHBoxLayout>
#include <QStackedWidget>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

// Diganti layar sungguhan satu per satu.
class EmptyScreen : public Screen
{
public:
    using Screen::Screen;
};

} // namespace

MainWindow::MainWindow(AppContext &context, QWidget *parent)
    : QWidget(parent), m_context(context), m_pages(new QStackedWidget(this)), m_login(new LoginScreen(context)),
      m_work(new QWidget), m_rail(new Rail(m_work)), m_scanner(new ScannerFilter(this)), m_stack(new QStackedWidget(m_work))
{
    setMinimumSize(1280, 680);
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
    for (const auto page : {Page::Cashier, Page::History, Page::Items, Page::Stock, Page::Settings}) {
        Screen *screen = nullptr;
        if (page == Page::Cashier) {
            auto *cashier = new CashierScreen(m_context, m_stack);
            connect(cashier, &CashierScreen::addItemRequested, this, [this](const QString &barcode) {
                go(Page::Items);
                if (m_page == Page::Items)
                    static_cast<ItemsScreen *>(this->screen(Page::Items))->startNew(barcode);
            });
            connect(&m_context.printer(), &ReceiptPrinter::finished, cashier, [this, cashier](qint64 id, const std::optional<Error> &error) {
                if (!error || error->code == ErrorCode::PrinterNotSet || cashier->showsSale(id))
                    return;
                if (m_page == Page::History)
                    toast(this, errorText(*error));
                else if (const auto receipt = m_context.sales().receipt(id)) // kasirnya sudah pindah ke pembeli berikutnya
                    toast(this, tr("Struk %1 belum tercetak. Cetak ulang lewat Riwayat.").arg(receiptNumber(receipt->number)));
            });
            screen = cashier;
        } else if (page == Page::History) {
            screen = new HistoryScreen(m_context, m_stack);
        } else if (page == Page::Items) {
            screen = new ItemsScreen(m_context, m_stack);
        } else if (page == Page::Stock) {
            screen = new StockScreen(m_context, m_stack);
        } else {
            screen = new EmptyScreen(m_stack);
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
    connect(m_scanner, &ScannerFilter::scanned, this, [this](const QString &code) { screen(m_page)->scan(code); });
    retranslate();
}

QList<Page> MainWindow::allowedPages() const
{
    if (m_context.isOwner())
        return {Page::Cashier, Page::History, Page::Items, Page::Stock, Page::Settings};
    return {Page::Cashier, Page::History};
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
    connect(m_setup, &SetupScreen::restored, this, &MainWindow::lock);
}

void MainWindow::enter(const User &user)
{
    m_context.user = user;
    if (m_setup)
        std::exchange(m_setup, nullptr)->deleteLater();
    m_pages->setCurrentWidget(m_work);
    m_rail->setPages(allowedPages());
    retranslate();
    open(Page::Cashier);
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
    m_scanner->setActive(target->acceptsScan());
    m_rail->setCurrent(page);
    updateBadge();
}

void MainWindow::updateBadge()
{
    m_rail->setBadge(Page::Items, m_context.isOwner() ? m_context.catalog().lowCount() : 0);
}

void MainWindow::lock()
{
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
    if (canLeave())
        QWidget::closeEvent(event);
    else
        event->ignore();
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
