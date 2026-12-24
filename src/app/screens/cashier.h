#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QStackedWidget;

namespace ks {

class Button;
class CartPanel;
class FlowLayout;
class PaymentPanel;
class RackView;
class SearchField;

// Layar jualan: rak di tengah, keranjang di kanan.
class CashierScreen : public Screen
{
    Q_OBJECT
public:
    explicit CashierScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override;
    void retranslate() override;

    // Tambah satu barang seperti hasil klik atau scan. Timbangan menanyakan beratnya, barang habis menawarkan tambah stok.
    void addUnit(qint64 itemId, qint64 unitId);
    void setCart(const Cart &cart);
    const Cart &cart() const { return m_cart; }

private:
    void showRack();
    void rebuildCategories();
    void searchEntered();
    bool change(const Cart &candidate, qint64 itemId, int highlight); // salah dan ada pesan kalau stoknya kurang
    void apply(const Cart &cart, int highlight);
    void step(int line, int direction);
    void editLine(int line);
    void editDiscount();
    void hold();
    void openHeld();
    void openPayment();
    void showCart(); // tutup lembar pembayaran

    AppContext &m_context;
    Cart m_cart;
    PricedCart m_priced;
    int m_highlight = -1;
    std::optional<qint64> m_category; // kosong: sering dibeli
    SearchField *m_search;
    QWidget *m_chips;
    QList<std::pair<std::optional<qint64>, Button *>> m_categoryButtons;
    RackView *m_rack;
    CartPanel *m_panel;
    PaymentPanel *m_payment;
    QStackedWidget *m_side;
};

} // namespace ks
