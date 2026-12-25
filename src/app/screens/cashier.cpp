#include "app/screens/cashier.h"

#include "app/dialogs/discount.h"
#include "app/dialogs/held.h"
#include "app/dialogs/quantity.h"
#include "app/dialogs/shortcuts.h"
#include "app/dialogs/zerostock.h"
#include "app/screens/cartpanel.h"
#include "app/screens/paymentpanel.h"
#include "app/screens/rack.h"
#include "app/sound.h"
#include "app/ui/controls.h"
#include "app/ui/emptystate.h"
#include "app/ui/flowlayout.h"
#include "app/ui/secondclick.h"
#include "app/ui/theme.h"
#include "app/ui/toast.h"

#include <QApplication>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QShortcut>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

CashierScreen::CashierScreen(AppContext &context, QWidget *parent)
    : Screen(parent), m_context(context), m_cart(Cart::fresh()), m_search(new SearchField(SearchField::Look::Scan, u"F2"_s, this)),
      m_chips(new QWidget(this)), m_shelf(new QStackedWidget(this)), m_rack(new RackView), m_empty(new EmptyState), m_panel(new CartPanel(this)),
      m_payment(new PaymentPanel(context, this)), m_side(new QStackedWidget(this))
{
    m_search->edit()->setObjectName(u"cashier.search"_s);
    m_search->edit()->installEventFilter(this);
    m_rack->setObjectName(u"cashier.rack"_s);
    m_shelf->addWidget(m_rack);
    m_shelf->addWidget(m_empty);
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
    middle->addWidget(m_shelf, 1);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(middle, 1);
    layout->addWidget(m_side);

    connect(m_search->edit(), &QLineEdit::textChanged, this, [this] {
        m_searchUsed = false;
        showRack();
    });
    connect(m_search->edit(), &QLineEdit::returnPressed, this, &CashierScreen::searchEntered);
    connect(m_rack, &RackView::picked, this, [this](qint64 id) {
        if (const auto item = m_context.catalog().item(id)) {
            addUnit(id, item->base().id);
            searchUsed();
        }
    });
    connect(m_empty, &EmptyState::actionClicked, this, [this] { emit addItemRequested(m_unknownBarcode); });
    connect(m_panel, &CartPanel::stepped, this, &CashierScreen::step);
    connect(m_panel, &CartPanel::qtyRequested, this, &CashierScreen::editLine);
    connect(m_panel, &CartPanel::discountRequested, this, &CashierScreen::editDiscount);
    connect(m_panel, &CartPanel::holdRequested, this, &CashierScreen::hold);
    connect(m_panel, &CartPanel::heldRequested, this, &CashierScreen::openHeld);
    connect(m_panel, &CartPanel::payRequested, this, &CashierScreen::openPayment);
    connect(m_payment, &PaymentPanel::back, this, &CashierScreen::showCart);
    connect(m_payment, &PaymentPanel::next, this, &CashierScreen::showCart);
    connect(m_payment, &PaymentPanel::typed, this, [this](const QString &text) {
        m_search->edit()->setFocus(); // kembaliannya tetap tampil sampai barang berikutnya dipilih
        m_search->edit()->insert(text);
    });
    connect(m_payment, &PaymentPanel::paid, this, [this] {
        apply(Cart::fresh(), -1);
        m_search->edit()->clear(); // pembeli berikutnya mulai dari awal
        showRack(); // stok di rak ikut turun
        emit stockChanged();
    });
    connect(m_payment, &PaymentPanel::refused, this, [this](const Error &error) {
        showCart();
        apply(m_cart, m_highlight); // tampilkan harga dan stok terbaru
        toast(this, errorText(error));
    });
    addShortcuts();
    live([this] {
        m_search->edit()->setPlaceholderText(tr("Scan barcode atau cari barang"));
        m_search->edit()->setAccessibleName(tr("Scan barcode atau cari barang"));
    });
}

void CashierScreen::addShortcuts()
{
    const auto add = [this](const QKeySequence &keys, const std::function<void()> &action) {
        auto *shortcut = new QShortcut(keys, this);
        shortcut->setAutoRepeat(false);
        connect(shortcut, &QShortcut::activated, this, action);
    };
    const auto addForCart = [this, add](const QKeySequence &keys, const std::function<void()> &action) {
        add(keys, [this, action] {
            if (!paying())
                action();
        });
    };
    add(Qt::Key_F1, [this] { showShortcuts(this); });
    add(Qt::Key_F2, [this] {
        m_search->edit()->setFocus();
        m_search->edit()->selectAll();
    });
    addForCart(Qt::Key_F3, [this] { editLine(m_highlight >= 0 ? m_highlight : int(m_cart.lines.size()) - 1); });
    addForCart(Qt::Key_F4, [this] { editDiscount(); });
    addForCart(Qt::Key_F6, [this] { hold(); });
    addForCart(Qt::Key_F7, [this] { openHeld(); });
    addForCart(Qt::Key_Delete, [this] { removeLine(m_highlight); });
    add(Qt::Key_F12, [this] { openPayment(); });
    for (const auto method : {PayMethod::Cash, PayMethod::Qris, PayMethod::Transfer, PayMethod::Debt}) {
        add(QKeySequence(Qt::CTRL | Qt::Key(Qt::Key_1 + int(method))), [this, method] {
            if (paying())
                m_payment->choose(method);
        });
    }
    add(Qt::Key_Escape, [this] {
        if (m_side->currentWidget() == m_panel)
            m_search->edit()->clear(); // dari hasil pencarian kembali ke rak
        showCart();
    });
}

bool CashierScreen::eventFilter(QObject *object, QEvent *event)
{
    // Kolom cari yang kosong tidak memerlukan Del, jadi Del berlaku untuk baris keranjang.
    if (object == m_search->edit() && event->type() == QEvent::ShortcutOverride
        && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Delete && m_search->edit()->text().isEmpty()) {
        event->ignore();
        return true;
    }
    return Screen::eventFilter(object, event);
}

bool CashierScreen::paying() const
{
    return m_side->currentWidget() == m_payment && !m_payment->isDone();
}

QLineEdit *CashierScreen::typingTarget() const
{
    return m_side->currentWidget() == m_payment && m_payment->isDone() ? m_search->edit() : nullptr;
}

bool CashierScreen::showsSale(qint64 saleId) const
{
    return isVisible() && m_side->currentWidget() == m_payment && m_payment->isDone() && m_payment->saleId() == saleId;
}

bool CashierScreen::searchingUnknown() const
{
    return !m_unknownBarcode.isEmpty() && m_search->edit()->text().simplified() == m_unknownBarcode;
}

void CashierScreen::refresh()
{
    rebuildCategories();
    m_frequent.clear();
    for (const auto &item : m_context.catalog().frequent())
        m_frequent << item.id;
    showRack();
    if (!m_unsaved) // kalau simpanannya gagal, yang benar hanya ada di layar
        m_cart = m_context.drafts().loadActive().value_or(Cart::fresh());
    m_highlight = -1;
    apply(m_cart, m_highlight);
    showCart();
}

void CashierScreen::retranslate()
{
    Screen::retranslate();
    m_panel->retranslate();
    m_payment->retranslate();
    if (!m_categoryButtons.isEmpty()) {
        rebuildCategories();
        showRack();
    }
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
    QList<Item> items;
    if (!text.isEmpty()) {
        items = catalog.search(text, {}, 60);
    } else if (m_category) {
        items = catalog.search({}, m_category, 1000);
    } else {
        for (const auto id : m_frequent) {
            if (auto item = catalog.item(id); item && !item->archived)
                items << std::move(*item);
        }
    }
    m_rack->setItems(items);
    if (m_rack->items().isEmpty())
        explainEmptyRack(text);
    m_shelf->setCurrentWidget(m_rack->items().isEmpty() ? static_cast<QWidget *>(m_empty) : m_rack);
}

void CashierScreen::explainEmptyRack(const QString &searched)
{
    const bool owner = m_context.isOwner();
    if (searchingUnknown()) {
        m_empty->setContent(tr("Barcode %1 belum terdaftar").arg(m_unknownBarcode),
                            owner ? tr("Tambahkan sekarang, atau scan barang lain.") : tr("Minta Pemilik menambah barang ini."),
                            owner ? tr("Tambah barang ini") : QString());
    } else if (!searched.isEmpty()) {
        m_empty->setContent(tr("\"%1\" tidak ketemu").arg(searched), tr("Cek ejaannya, atau coba kata yang lebih pendek."));
    } else if (m_category) {
        m_empty->setContent(tr("Belum ada barang di kategori ini"), tr("Pilih kategori lain, atau cari barangnya di atas."));
    } else {
        m_empty->setContent(tr("Belum ada barang"), owner ? tr("Tambah barang pertamamu lewat menu Barang.")
                                                          : tr("Minta Pemilik menambah barang lewat menu Barang."));
    }
}

void CashierScreen::searchEntered()
{
    const auto text = m_search->edit()->text().simplified();
    if (text.isEmpty()) {
        if (typingTarget()) // ketikannya sudah dihapus lagi: sama seperti Transaksi baru
            showCart();
        return;
    }
    if (m_searchUsed) {
        m_search->edit()->clear();
        return;
    }
    // Barcode yang diketik sendiri, atau dari scanner yang terlalu lambat untuk dikenali, sama saja dengan scan.
    const bool digits = std::all_of(text.begin(), text.end(), [](QChar c) { return c.isDigit(); });
    if (m_context.catalog().findBarcode(text) || (digits && m_rack->items().isEmpty())) {
        m_search->edit()->clear();
        scan(text);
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

void CashierScreen::searchUsed()
{
    if (!m_rack->hasFocus()) // diklik; yang memakai Tab dan panah tetap di rak
        m_search->edit()->setFocus();
    m_search->edit()->selectAll(); // hasilnya masih tampil, tetapi ketikan berikutnya menggantikannya
    m_usedSearch = m_search->edit()->text();
    m_searchUsed = !m_usedSearch.isEmpty();
}

void CashierScreen::scan(const QString &code)
{
    const auto beep = [this](Beep kind) {
        if (m_context.settings().cashier().sound)
            playBeep(kind);
    };
    const auto refuse = [&](const QString &why) {
        beep(Beep::Fail);
        toast(this, why);
    };
    if (QApplication::activeModalWidget())
        return refuse(tr("Selesaikan isian ini dulu sebelum scan barang lain."));
    if (paying()) {
        m_payment->scanRefused();
        return refuse(tr("Selesaikan pembayaran dulu sebelum scan barang lain."));
    }
    // Angka pertama scannya sempat masuk ke kolom cari, jadi m_searchUsed sudah tidak bisa dipakai di sini.
    if (searchingUnknown() || m_search->edit()->text() == m_usedSearch)
        m_search->edit()->clear();

    const auto hit = m_context.catalog().findBarcode(code);
    const auto item = hit ? m_context.catalog().item(hit->itemId) : std::nullopt;
    if (!item) {
        beep(Beep::Fail);
        if (m_side->currentWidget() == m_payment)
            showCart();
        m_unknownBarcode = code.simplified();
        m_search->edit()->setText(m_unknownBarcode);
        m_search->edit()->selectAll();
        return;
    }
    if (hit->archived)
        return refuse(errorText({ErrorCode::ItemArchived, {item->name}}));
    // Kalau perlu bertanya dulu, bunyinya mendahului dialog.
    const bool asks = item->stockQty <= 0 || (item->kind != SellKind::Count && item->unit(hit->unitId)->isBase);
    if (asks)
        beep(item->stockQty > 0 ? Beep::Ok : Beep::Fail);
    const bool added = addUnit(hit->itemId, hit->unitId);
    if (!asks)
        beep(added ? Beep::Ok : Beep::Fail);
}

bool CashierScreen::addUnit(qint64 itemId, qint64 unitId)
{
    auto item = m_context.catalog().item(itemId);
    if (!item || !item->unit(unitId))
        return false;
    if (m_side->currentWidget() == m_payment)
        showCart();
    if (item->stockQty <= 0) {
        if (!addMissingStock(this, m_context, *item))
            return false;
        showRack();
        emit stockChanged();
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
            return true;
        }
        const auto candidate = [&](const QuantityChoice &choice) {
            Cart next = m_cart;
            next.lines << CartLine{itemId, choice.unitId, choice.qty};
            return next;
        };
        const auto choice = askQuantity(this, *item, unitId, {}, m_context.settings().cashier().weighStep, [&](const QuantityChoice &c) {
            return m_context.sales().checkQty(candidate(c), itemId);
        });
        return choice && change(candidate(*choice), itemId, int(m_cart.lines.size()));
    }
    Cart next = m_cart;
    if (line >= 0)
        next.lines[line].qty += 1000;
    else
        next.lines << CartLine{itemId, unitId, 1000};
    return change(next, itemId, line >= 0 ? line : int(next.lines.size()) - 1);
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

void CashierScreen::forgetCart()
{
    m_cart = Cart::fresh();
    m_unsaved = false;
}

void CashierScreen::setCart(const Cart &cart)
{
    apply(cart, -1);
}

void CashierScreen::apply(const Cart &cart, int highlight)
{
    m_cart = cart;
    m_priced = m_context.sales().price(m_cart);
    // Izin Pemilik berlaku untuk belanja sebesar waktu diizinkan. Kalau Pemilik sendiri yang menguranginya, izinnya ikut.
    if (m_cart.discountApprovedBy && m_context.isOwner())
        m_cart.discountApprovedFor = qMin(m_cart.discountApprovedFor, m_priced.subtotal);
    const bool expired = m_cart.discountApprovedBy && m_priced.subtotal < m_cart.discountApprovedFor;
    if (expired || m_cart.discount > m_priced.subtotal || (m_cart.lines.isEmpty() && m_cart.discount > 0)) {
        m_cart.discount = 0; // diskon lama tidak berlaku untuk keranjang yang lebih kecil
        m_cart.discountApprovedBy.reset();
        m_cart.discountApprovedFor = 0;
        m_priced = m_context.sales().price(m_cart);
        if (!m_cart.lines.isEmpty())
            toast(this, expired ? tr("Diskonnya dihapus karena belanjanya berkurang. Minta izin Pemilik lagi.")
                                : tr("Diskonnya dihapus karena lebih besar dari belanjanya."));
    }
    m_highlight = highlight < m_cart.lines.size() ? highlight : int(m_cart.lines.size()) - 1;
    const auto saved = m_context.drafts().saveActive(m_cart);
    m_unsaved = !saved.ok();
    if (m_unsaved)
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
        ignoreSecondClick(true); // tombolnya sekarang milik barang berikutnya
        m_search->edit()->setFocus();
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

void CashierScreen::removeLine(int line)
{
    if (line < 0 || line >= m_cart.lines.size())
        return;
    const auto name = m_priced.lines[line].itemName;
    const auto discount = m_cart.discount;
    Cart next = m_cart;
    next.lines.removeAt(line);
    apply(next, qMax(0, line - 1)); // sorotannya pindah, supaya terlihat baris mana yang dihapus berikutnya
    if (m_cart.discount == discount && !m_unsaved) // pesan diskon yang gugur atau simpanan yang gagal lebih penting
        toast(this, tr("%1 dihapus dari keranjang.").arg(name));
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
    next.discountApprovedFor = choice->approvedBy ? m_priced.subtotal : 0;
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
    if (m_searchUsed)
        m_search->edit()->selectAll();
}

void CashierScreen::hold()
{
    if (m_cart.lines.isEmpty())
        return;
    const auto label = askHoldLabel(this, m_cart.label); // yang pernah ditahan sudah punya nama
    if (!label)
        return;
    if (const auto held = m_context.drafts().hold(m_cart, *label); !held.ok()) {
        toast(this, errorText(held.error()));
        return;
    }
    apply(Cart::fresh(), -1);
    m_search->edit()->clear();
    toast(this, tr("Transaksi ditahan. Buka lagi lewat tombol Ditahan."));
    m_search->edit()->setFocus();
}

void CashierScreen::openHeld()
{
    if (m_unsaved) // keranjang ini hanya ada di layar; simpan dulu supaya ikut ditahan waktu yang lain dibuka
        apply(m_cart, m_highlight);
    if (m_unsaved)
        return;
    const auto token = chooseHeld(this, m_context);
    if (token) {
        if (const auto cart = m_context.drafts().resume(*token)) {
            apply(*cart, -1);
            m_search->edit()->clear(); // ketikan itu milik pembeli sebelumnya
            showCart();
            return;
        }
    }
    apply(m_cart, m_highlight); // jumlah yang ditahan bisa berkurang karena ada yang dibuang
}

} // namespace ks
