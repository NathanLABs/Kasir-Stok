#include "app/mainwindow.h"

#include "app/ui/screen.h"

#include <QEvent>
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
    void refresh() override {}
    void retranslate() override {}
};

} // namespace

MainWindow::MainWindow(AppContext &context, QWidget *parent)
    : QWidget(parent), m_context(context), m_rail(new Rail(this)), m_stack(new QStackedWidget(this))
{
    setMinimumSize(1280, 680);
    setAttribute(Qt::WA_StyledBackground);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addWidget(m_rail);
    layout->addWidget(m_stack, 1);
    for (const auto page : {Page::Cashier, Page::History, Page::Items, Page::Stock, Page::Settings}) {
        auto *screen = new EmptyScreen(m_stack);
        m_stack->addWidget(screen);
        m_screens << std::pair<Page, Screen *>(page, screen);
    }
    connect(m_rail, &Rail::picked, this, &MainWindow::go);
    connect(m_rail, &Rail::userClicked, this, &MainWindow::lock);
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

void MainWindow::enter(const User &user)
{
    m_context.user = user;
    m_rail->setPages(allowedPages());
    retranslate();
    go(Page::Cashier);
}

void MainWindow::go(Page page)
{
    if (m_context.user && allowedPages().contains(page)) {
        m_page = page;
        auto *target = screen(page);
        target->refresh();
        m_stack->setCurrentWidget(target);
    }
    m_rail->setCurrent(m_page);
}

void MainWindow::lock()
{
    m_context.user.reset();
    emit locked();
}

void MainWindow::retranslate()
{
    const auto name = m_context.settings().shop().name;
    setWindowTitle(name.isEmpty() ? u"Kasir Stok"_s : u"Kasir Stok, "_s + name);
    m_rail->retranslate();
    if (m_context.user)
        m_rail->setUser(m_context.user->name, m_context.isOwner() ? tr("Pemilik") : tr("Kasir", "peran"));
    for (const auto &[page, screen] : m_screens)
        screen->retranslate();
}

void MainWindow::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QWidget::changeEvent(event);
}

} // namespace ks
