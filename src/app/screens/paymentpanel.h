#pragma once

#include "app/appcontext.h"

#include <QElapsedTimer>
#include <QFrame>

class QLabel;
class QStackedWidget;

namespace ks {

class Button;
class MoneyEdit;
class Segmented;

// Lembar kanan layar Kasir saat membayar: cara bayar dan uang diterima, lalu kembalian.
class PaymentPanel : public QFrame
{
    Q_OBJECT
public:
    explicit PaymentPanel(AppContext &context, QWidget *parent = nullptr);

    void start(const Cart &cart, Rupiah total); // selalu mulai dari Tunai dengan isian kosong
    void choose(PayMethod method);               // tidak ada akibatnya setelah tersimpan
    void scanRefused();                          // karakter pertamanya sempat dikira ketikan kasir
    bool isDone() const;                         // sudah tersimpan dan menampilkan kembalian
    qint64 saleId() const { return m_result ? m_result->saleId : 0; }
    void retranslate();

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

signals:
    void paid(const ks::SaleResult &result); // sudah tersimpan
    void refused(const ks::Error &error);    // ada yang harus dibereskan di keranjang
    void back();
    void next(); // transaksi baru
    void typed(const QString &text); // kembaliannya masih tampil, dan barang berikutnya sudah mulai diketik

private:
    QWidget *buildPayPage();
    QWidget *buildCash();
    QWidget *buildQris();
    QWidget *buildCredit();
    QWidget *buildDonePage();
    PayMethod method() const;
    void sync(); // kembalian, tombol, dan bagian yang terlihat
    void focusInput();
    void askCustomer(); // kasbon perlu nama pelanggannya
    void finish();
    void showDone(const SaleResult &result);
    bool willPrint() const; // struk dicetak begitu transaksi tersimpan
    void printReceipt();
    void showPrintState();

    AppContext &m_context;
    Cart m_cart;
    Rupiah m_due = 0;
    bool m_busy = false;
    std::optional<SaleResult> m_result;
    enum class PrintState { NotAsked, NoPrinter, Sending, Printed, Failed } m_printState = PrintState::NotAsked;
    std::optional<Error> m_printError;
    QElapsedTimer m_doneSince;
    QElapsedTimer m_typed; // ketikan nyasar terakhir
    bool m_stray = false;  // yang terakhir diketik bukan uang, misalnya nama barang
    std::optional<Customer> m_customer; // yang kasbon
    QElapsedTimer m_pickedSince;

    QStackedWidget *m_pages;
    QLabel *m_title;
    Button *m_back;
    QLabel *m_totalLabel;
    QLabel *m_total;
    Segmented *m_method;
    QWidget *m_cash;
    QLabel *m_receivedLabel;
    MoneyEdit *m_received;
    QList<Button *> m_quick;
    QFrame *m_changeBox;
    QLabel *m_changeLabel;
    QLabel *m_change;
    QWidget *m_qrisBox;
    class Picture *m_qris;
    QWidget *m_qrisEmpty;
    QLabel *m_qrisMissing;
    QLabel *m_qrisHelp;
    QWidget *m_credit;
    QLabel *m_customerName;
    QLabel *m_customerDebt;
    Button *m_customerButton;
    class Field *m_downField;
    MoneyEdit *m_down;
    QLabel *m_debtLabel;
    QLabel *m_debt;
    QFrame *m_check;
    QLabel *m_checkTitle;
    QLabel *m_checkText;
    QLabel *m_error;
    Button *m_finish;

    QLabel *m_doneTitle;
    QLabel *m_doneLabel;
    QLabel *m_doneChange;
    QLabel *m_doneText;
    QFrame *m_printBox;
    QLabel *m_printTitle;
    QLabel *m_printStatus;
    Button *m_reprint;
    Button *m_new;
};

} // namespace ks
