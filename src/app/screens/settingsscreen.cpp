#include "app/screens/settingsscreen.h"

#include "app/google/googlesheets.h"
#include "app/settings/aboutpage.h"
#include "app/settings/backuppage.h"
#include "app/settings/cashierpage.h"
#include "app/settings/googlepage.h"
#include "app/settings/languagepage.h"
#include "app/settings/peoplepage.h"
#include "app/settings/receiptpage.h"
#include "app/settings/shoppage.h"
#include "app/ui/controls.h"

#include <QHBoxLayout>
#include <QScrollBar>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

SettingsScreen::SettingsScreen(AppContext &context, QWidget *parent) : Screen(parent), m_stack(new QStackedWidget(this))
{
    m_pages = {new ShopPage(context),   new ReceiptPage(context),  new CashierPage(context), new PeoplePage(context),
               new BackupPage(context), new LanguagePage(context)};
    if (context.google().isAvailable())
        m_pages << new GooglePage(context);
    m_pages << new AboutPage(context);
    auto *title = makeLabel({}, "title", this);
    live([title] { title->setText(tr("Pengaturan")); });
    auto *panel = makePanel("white", this);
    panel->setFixedWidth(268);
    auto *names = new QVBoxLayout(panel);
    names->setContentsMargins(10, 10, 10, 10);
    names->setSpacing(4);
    for (int i = 0; i < m_pages.size(); ++i) {
        auto *button = new Button({}, panel, Button::Kind::Nav);
        button->setObjectName(u"settings.nav.%1"_s.arg(i));
        connect(button, &QPushButton::clicked, this, [this, i] { open(i); });
        names->addWidget(button);
        m_nav << button;
        auto *holder = new QWidget;
        holder->setMaximumWidth(828); // jangan di halamannya, tinggi gulirannya jadi salah hitung
        auto *inside = new QVBoxLayout(holder);
        inside->setContentsMargins(0, 0, 8, 0);
        inside->addWidget(m_pages[i]);
        m_stack->addWidget(makeScroll(holder));
        connect(m_pages[i], &SettingsPage::shopChanged, this, &SettingsScreen::shopChanged);
        connect(m_pages[i], &SettingsPage::restored, this, &SettingsScreen::restored);
    }
    auto *left = new QVBoxLayout;
    left->setSpacing(14);
    left->addWidget(title);
    left->addWidget(panel);
    left->addStretch();
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(20, 18, 12, 18);
    layout->setSpacing(18);
    layout->addLayout(left);
    layout->addWidget(m_stack, 1);
    SettingsScreen::retranslate();
}

SettingsPage *SettingsScreen::current() const
{
    return m_pages[m_stack->currentIndex()];
}

void SettingsScreen::refresh()
{
    m_stack->setCurrentIndex(0);
    current()->refresh();
    for (int i = 0; i < m_nav.size(); ++i)
        m_nav[i]->setChecked(i == 0);
}

void SettingsScreen::retranslate()
{
    Screen::retranslate();
    for (int i = 0; i < m_pages.size(); ++i) {
        m_pages[i]->retranslate();
        m_nav[i]->setLabel(m_pages[i]->title());
    }
}

bool SettingsScreen::isDirty() const
{
    return current()->isDirty();
}

bool SettingsScreen::canLeave()
{
    return current()->canLeave();
}

void SettingsScreen::open(int index)
{
    if (index != m_stack->currentIndex() && canLeave()) {
        m_stack->setCurrentIndex(index);
        current()->refresh();
        static_cast<QScrollArea *>(m_stack->currentWidget())->verticalScrollBar()->setValue(0);
        m_nav[index]->setFocus();
    }
    for (int i = 0; i < m_nav.size(); ++i)
        m_nav[i]->setChecked(i == m_stack->currentIndex());
}

} // namespace ks
