#include "app/screens/cashier.h"

#include "app/dialogs/discount.h"
#include "app/dialogs/held.h"
#include "app/dialogs/quantity.h"
#include "app/dialogs/zerostock.h"
#include "app/screens/cartpanel.h"
#include "app/screens/paymentpanel.h"
#include "app/screens/rack.h"
#include "app/ui/controls.h"
#include "app/ui/flowlayout.h"
#include "app/ui/theme.h"
#include "app/ui/toast.h"

#include <QHBoxLayout>
#include <QShortcut>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

CashierScreen::CashierScreen(AppContext &context, QWidget *parent)
    : Screen(parent), m_context(context), m_cart(Cart::fresh()), m_search(new SearchField(SearchField::Look::Scan, u"F2"_s, this)),
      m_chips(new QWidget(this)), m_rack(new RackView(this)), m_panel(new CartPanel(this)),
      m_payment(new PaymentPanel(context, this)), m_side(new QStackedWidget(this))
{
    m_search->edit()->setObjectName(u"cashier.search"_s);
    m_rack->setObjectName(u"cashier.rack"_s);
    new FlowLayout(m_chips, 8);
    m_side->setFixedWidth(440);
    m_side->addWidget(m_panel);
    m_side->addWidget(m_payment);

    auto *middle = new QVBoxLayout;
    middle->setContentsMargins(20, 18, 10, 14);
    middle->setSpacing(14);
    auto *searchRow = new QHBoxLayout;
    searchRow->setContentsMargins(0, 0, 10, 0);
    searchRow->addWidget(m_search);
    middle->addLayout(searchRow);
    middle->addWidget(m_chips);
    middle->addSpacing(-12); // rak sudah punya ruang sendiri untuk lencana jumlah
    middle->addWidget(m_rack, 1);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(middle, 1);
    layout->addWidget(m_side);

    connect(m_search->edit(), &QLineEdit::textChanged, this, &CashierScreen::showRack);
    connect(m_search->edit(), &QLineEdit::returnPressed, this, &CashierScreen::searchEntered);
    connect(m_rack, &RackView::picked, this, [this](qint64 id) {
        if (const auto item = m_context.catalog().item(id))
            addUnit(id, item->base().id);
    });
    connect(m_panel, &CartPanel::stepped, this, &CashierScreen::step);
    connect(m_panel, &CartPanel::qtyRequested, this, &CashierScreen::editLine);
    connect(m_panel, &CartPanel::discountRequested, this, &CashierScreen::editDiscount);
    connect(m_panel, &CartPanel::holdRequested, this, &CashierScreen::hold);
    connect(m_panel, &CartPanel::heldRequested, this, &CashierScreen::openHeld);
    connect(m_panel, &CartPanel::payRequested, this, &CashierScreen::openPayment);
    connect(m_payment, &PaymentPanel::back, this, &CashierScreen::showCart);
    connect(m_payment, &PaymentPanel::next, this, &CashierScreen::showCart);
    connect(m_payment, &PaymentPanel::paid, this, [this] {
        apply(Cart::fresh(), -1);
        showRack(); // stok di rak ikut turun
    });
    connect(m_payment, &PaymentPanel::refused, this, [this](const Error &error) {
        showCart();
        apply(m_cart, m_highlight); // tampilkan harga dan stok terbaru
        toast(this, errorText(error));
    });
    connect(new QShortcut(Qt::Key_F12, this), &QShortcut::activated, this, &CashierScreen::openPayment);
    connect(new QShortcut(Qt::Key_Escape, this), &QShortcut::activated, this, &CashierScreen::showCart);
    live([this] {
        m_search->edit()->setPlaceholderText(tr("Scan barcode atau cari barang"));
        m_search->edit()->setAccessibleName(tr("Scan barcode atau cari barang"));
    });
}

void CashierScreen::refresh()
{
    rebuildCategories();
    showRack();
    const auto saved = m_context.drafts().loadActive();
    m_cart = saved.value_or(Cart::fresh());
    m_highlight = -1;
    apply(m_cart, m_highlight);
    showCart();
}

void CashierScreen::retranslate()
{
    Screen::retranslate();
    m_panel->retranslate();
    m_payment->retranslate();
    if (!m_categoryButtons.isEmpty())
        rebuildCategories();
}

void CashierScreen::rebuildCategories()
{
    for (const auto &[id, button] : std::exchange(m_categoryButtons, {}))
        delete button;
    QHash<qint64, int> colors;
    const auto add = [&](std::optional<qint64> id, const QString &label, const QString &name, const QColor &color) {
        auto *button = new Button(label, m_chips, Button::Kind::Chip);
        button->setObjectName(u"category."_s + name);
        button->setChipColor(color);
        connect(button, &QPushButton::clicked, this, [this, id] {
            m_category = id;
            m_search->edit()->clear();
            showRack();
        });
        m_chips->layout()->addWidget(button);
        button->show();
        m_categoryButtons << std::pair(id, button);
    };
    add({}, tr("Sering dibeli"), u"often"_s, theme::color(theme::Token::White));
    int index = 0;
    for (const auto &c : m_context.catalog().categories()) {
        colors.insert(c.id, c.color);
        add(c.id, c.name, QString::number(++index), theme::categoryColor(c.color));
    }
    if (m_category && !colors.contains(*m_category))
        m_category.reset();
    m_rack->setCategoryColors(colors);
}

void CashierScreen::showRack()
{
    const auto text = m_search->edit()->text().simplified();
    for (const auto &[id, button] : m_categoryButtons)
        button->setChecked(text.isEmpty() && id == m_category);
    auto &catalog = m_context.catalog();
    m_rack->setItems(!text.isEmpty() ? catalog.search(text, {}, 60)
                     : m_category    ? catalog.search({}, m_category, 1000)
                                     : catalog.frequent());
}

void CashierScreen::searchEntered()
{
    const auto text = m_search->edit()->text();
    if (text.simplified().isEmpty())
        return;
    if (const auto hit = m_context.catalog().findBarcode(text); hit && !hit->archived) {
        m_search->edit()->clear();
        addUnit(hit->itemId, hit->unitId);
        return;
    }
    if (m_rack->items().isEmpty()) {
        m_search->edit()->selectAll();
        return;
    }
    const auto item = m_rack->items().first();
    m_search->edit()->clear();
    addUnit(item.id, item.base().id);
}

void CashierScreen::addUnit(qint64 itemId, qint64 unitId)
{
    auto item = m_context.catalog().item(itemId);
    if (!item || !item->unit(unitId))
        return;
    if (m_side->currentWidget() == m_payment)
        showCart();
    if (item->stockQty <= 0) {
        if (!addMissingStock(this, m_context, *item))
            return;
        showRack();
        item = m_context.catalog().item(itemId);
    }
    int line = -1;
    for (int i = 0; i < m_cart.lines.size(); ++i) {
        if (m_cart.lines[i].itemId == itemId && m_cart.lines[i].unitId == unitId)
            line = i;
    }
    if (item->kind != SellKind::Count && item->unit(unitId)->isBase) {
        if (line >= 0) {
            editLine(line);
            return;
        }
        const auto candidate = [&](const QuantityChoice &choice) {
            Cart next = m_cart;
            next.lines << CartLine{itemId, choice.unitId, choice.qty};
            return next;
        };
        const auto choice = askQuantity(this, *item, unitId, {}, m_context.settings().cashier().weighStep, [&](const QuantityChoice &c) {
            return m_context.sales().checkQty(candidate(c), itemId);
        });
        if (choice)
            change(candidate(*choice), itemId, int(m_cart.lines.size()));
        return;
    }
    Cart next = m_cart;
    if (line >= 0)
        next.lines[line].qty += 1000;
    else
        next.lines << CartLine{itemId, unitId, 1000};
    change(next, itemId, line >= 0 ? line : int(next.lines.size()) - 1);
}

bool CashierScreen::change(const Cart &candidate, qint64 itemId, int highlight)
{
    if (const auto enough = m_context.sales().checkQty(candidate, itemId); !enough.ok()) {
        toast(this, errorText(enough.error()));
        return false;
    }
    apply(candidate, highlight);
    return true;
}

void CashierScreen::setCart(const Cart &cart)
{
    apply(cart, -1);
}

void CashierScreen::apply(const Cart &cart, int highlight)
{
    m_cart = cart;
    m_priced = m_context.sales().price(m_cart);
    if (m_cart.discount > m_priced.subtotal || (m_cart.lines.isEmpty() && m_cart.discount > 0)) {
        m_cart.discount = 0; // diskon lama tidak berlaku untuk keranjang yang lebih kecil
        m_cart.discountApprovedBy.reset();
        m_priced = m_context.sales().price(m_cart);
    }
    m_highlight = highlight < m_cart.lines.size() ? highlight : int(m_cart.lines.size()) - 1;
    if (const auto saved = m_context.drafts().saveActive(m_cart); !saved.ok())
        toast(this, errorText(saved.error()));

    QHash<qint64, Milli> quantities;
    for (const auto &line : m_priced.lines)
        quantities[line.line.itemId] += line.baseQty;
    m_rack->setCartQty(quantities);
    m_panel->show(m_priced, m_highlight, int(m_context.drafts().held().size()));
}

void CashierScreen::step(int line, int direction)
{
    if (line < 0 || line >= m_cart.lines.size())
        return;
    Cart next = m_cart;
    const auto item = m_context.catalog().item(next.lines[line].itemId);
    const auto *unit = item ? item->unit(next.lines[line].unitId) : nullptr;
    const Milli size = unit && unit->isBase && item->kind != SellKind::Count ? 250 : 1000;
    next.lines[line].qty += direction * size;
    if (next.lines[line].qty <= 0) {
        next.lines.removeAt(line);
        apply(next, -1);
    } else if (direction < 0) {
        apply(next, line);
    } else {
        change(next, m_cart.lines[line].itemId, line);
    }
}

void CashierScreen::editLine(int line)
{
    if (line < 0 || line >= m_cart.lines.size())
        return;
    const auto current = m_cart.lines[line];
    const auto item = m_context.catalog().item(current.itemId);
    if (!item || !item->unit(current.unitId))
        return;
    // Kalau satuannya diganti ke yang sudah ada di keranjang, kedua barisnya digabung.
    const auto candidate = [&](const QuantityChoice &choice) {
        Cart next = m_cart;
        next.lines[line] = {current.itemId, choice.unitId, choice.qty};
        for (int i = int(next.lines.size()) - 1; i >= 0; --i) {
            if (i != line && next.lines[i].itemId == current.itemId && next.lines[i].unitId == choice.unitId) {
                next.lines[line].qty += next.lines[i].qty;
                next.lines.removeAt(i);
                break;
            }
        }
        return next;
    };
    const auto choice = askQuantity(this, *item, current.unitId, current.qty, m_context.settings().cashier().weighStep,
                                    [&](const QuantityChoice &c) { return m_context.sales().checkQty(candidate(c), current.itemId); });
    if (choice)
        change(candidate(*choice), current.itemId, line);
}

void CashierScreen::editDiscount()
{
    if (m_cart.lines.isEmpty())
        return;
    const auto choice = askDiscount(this, m_context, m_priced.subtotal, m_cart.discount);
    if (!choice)
        return;
    Cart next = m_cart;
    next.discount = choice->amount;
    next.discountApprovedBy = choice->approvedBy;
    apply(next, m_highlight);
}

void CashierScreen::openPayment()
{
    if (m_side->currentWidget() == m_payment || m_cart.lines.isEmpty())
        return;
    apply(m_cart, m_highlight); // harga dan stok terbaru
    if (const auto ready = SaleService::check(m_priced); !ready.ok()) {
        toast(this, errorText(ready.error()));
        return;
    }
    m_side->setCurrentWidget(m_payment);
    m_payment->start(m_cart, m_priced.total);
}

void CashierScreen::showCart()
{
    m_side->setCurrentWidget(m_panel);
    m_search->edit()->setFocus();
}

void CashierScreen::hold()
{
    if (m_cart.lines.isEmpty())
        return;
    const auto label = askHoldLabel(this);
    if (!label)
        return;
    if (const auto held = m_context.drafts().hold(m_cart, *label); !held.ok()) {
        toast(this, errorText(held.error()));
        return;
    }
    apply(Cart::fresh(), -1);
    toast(this, tr("Transaksi ditahan. Buka lagi lewat tombol Ditahan."));
    m_search->edit()->setFocus();
}

void CashierScreen::openHeld()
{
    const auto token = chooseHeld(this, m_context);
    if (token) {
        if (const auto cart = m_context.drafts().resume(*token)) {
            apply(*cart, -1);
            return;
        }
    }
    apply(m_cart, m_highlight); // jumlah yang ditahan bisa berkurang karena ada yang dibuang
}

} // namespace ks
