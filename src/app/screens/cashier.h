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

// Layar jualan: rak di tengah, keranjang di kanan.
class CashierScreen : public Screen
{
    Q_OBJECT
public:
    explicit CashierScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override;
    void retranslate() override;
    bool acceptsScan() const override { return true; }
    void scan(const QString &code) override; // berbunyi kalau berhasil maupun gagal
    QLineEdit *typingTarget() const override; // kolom cari, selagi kembaliannya tampil

    // Tambah satu barang seperti hasil klik atau scan. Timbangan menanyakan beratnya, barang habis menawarkan tambah stok.
    // false: keranjangnya tidak berubah.
    bool addUnit(qint64 itemId, qint64 unitId);
    void setCart(const Cart &cart);
    void forgetCart(); // seluruh datanya baru saja diganti; keranjang berikutnya dibaca dari data yang baru
    const Cart &cart() const { return m_cart; }
    bool showsSale(qint64 saleId) const; // hasil transaksi ini sedang tampil, termasuk keadaan struknya

signals:
    void addItemRequested(const QString &barcode); // Pemilik ingin mendaftarkan barcode yang belum dikenal

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    void addShortcuts();
    bool paying() const; // lembar pembayaran terbuka dan belum tersimpan
    bool searchingUnknown() const; // kolom cari masih berisi barcode yang tidak dikenal itu
    void showRack();
    void explainEmptyRack(const QString &searched);
    void rebuildCategories();
    void searchEntered();
    void searchUsed(); // barangnya sudah diambil dari hasil pencarian
    bool change(const Cart &candidate, qint64 itemId, int highlight); // salah dan ada pesan kalau stoknya kurang
    void apply(const Cart &cart, int highlight);
    void step(int line, int direction);
    void editLine(int line);
    void removeLine(int line);
    void editDiscount();
    void hold();
    void openHeld();
    void openPayment();
    void showCart(); // tutup lembar pembayaran

    AppContext &m_context;
    Cart m_cart;
    PricedCart m_priced;
    int m_highlight = -1;
    bool m_unsaved = false; // simpanan terakhir gagal, misalnya karena disk penuh
    bool m_searchUsed = false; // Enter berikutnya mengosongkan pencarian, tidak menambah barang
    QString m_usedSearch;      // pencarian yang barangnya terakhir diambil
    std::optional<qint64> m_category; // kosong: sering dibeli
    QList<qint64> m_frequent;         // dihitung waktu layarnya dibuka, supaya kotaknya tidak berpindah selama jualan
    QString m_unknownBarcode; // scan terakhir yang tidak dikenal
    SearchField *m_search;
    QWidget *m_chips;
    QList<std::pair<std::optional<qint64>, Button *>> m_categoryButtons;
    QStackedWidget *m_shelf; // rak, atau penjelasan kalau kosong
    RackView *m_rack;
    EmptyState *m_empty;
    CartPanel *m_panel;
    PaymentPanel *m_payment;
    QStackedWidget *m_side;
};

} // namespace ks
