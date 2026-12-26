#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QStackedWidget;

namespace ks {

class Button;
class CartPanel;
class EmptyState;
class PaymentPanel;
class RackView;
class SearchField;

class CashierScreen : public Screen
{
    Q_OBJECT
public:
    explicit CashierScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override;
    void retranslate() override;
    bool acceptsScan() const override { return true; }
    void scan(const QString &code) override;
    QLineEdit *typingTarget() const override;

    // false = keranjangnya tidak berubah
    bool addUnit(qint64 itemId, qint64 unitId);
    void setCart(const Cart &cart);
    void forgetCart();
    const Cart &cart() const { return m_cart; }
    bool showsSale(qint64 saleId) const;

signals:
    void addItemRequested(const QString &barcode);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void addShortcuts();
    bool paying() const;
    bool searchingUnknown() const;
    void showRack();
    void explainEmptyRack(const QString &searched);
    void rebuildCategories();
    void searchEntered();
    void searchUsed();
    bool change(const Cart &candidate, qint64 itemId, int highlight);
    void apply(const Cart &cart, int highlight);
    void step(int line, int direction);
    void editLine(int line);
    void removeLine(int line);
    void editDiscount();
    void hold();
    void openHeld();
    void openPayment();
    void showCart();

    AppContext &m_context;
    Cart m_cart;
    PricedCart m_priced;
    int m_highlight = -1;
    bool m_unsaved = false;
    bool m_searchUsed = false;
    QString m_usedSearch;
    std::optional<qint64> m_category;
    QList<qint64> m_frequent;
    QString m_unknownBarcode;
    SearchField *m_search;
    QWidget *m_chips;
    QList<std::pair<std::optional<qint64>, Button *>> m_categoryButtons;
    QStackedWidget *m_shelf;
    RackView *m_rack;
    EmptyState *m_empty;
    CartPanel *m_panel;
    PaymentPanel *m_payment;
    QStackedWidget *m_side;
};

} // namespace ks
