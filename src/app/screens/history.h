#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QFrame;
class QLabel;
class QScrollArea;

namespace ks {

class Button;
class ReceiptView;
class SearchField;
class Segmented;
class TablePanel;

// Transaksi per hari di kiri, dan struknya di kanan: cetak ulang, PDF, dan pembatalan.
class HistoryScreen : public Screen
{
    Q_OBJECT
public:
    explicit HistoryScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override; // kembali ke hari ini
    void retranslate() override;

    // Tempat menyimpan PDF. Bawaannya dialog Windows; tes menggantinya.
    void setPathChooser(std::function<QString(const QString &suggested)> chooser) { m_choosePath = std::move(chooser); }

private:
    enum class Day { Today, Yesterday, Other };

    QWidget *buildReceipt();
    QDate date() const;
    void setDay(Day day);
    void pickDate();
    void fill();
    void showSale(std::optional<qint64> id);
    void reprint();
    void savePdf();
    void voidSale();
    void returnGoods();
    void explain();
    int paperMm() const;
    QString printProblem() const; // kosong kalau printernya sudah dipilih

    AppContext &m_context;
    Day m_day = Day::Today;
    QDate m_other;
    std::optional<Receipt> m_receipt; // yang sedang tampil
    std::function<QString(const QString &)> m_choosePath;

    Button *m_today;
    Button *m_yesterday;
    Button *m_pick;
    SearchField *m_search;
    TablePanel *m_list;
    QLabel *m_summary;
    QLabel *m_title;
    Segmented *m_paper;
    QScrollArea *m_scroll;
    ReceiptView *m_preview;
    QLabel *m_nothing;
    QFrame *m_voided;
    QLabel *m_voidedTitle;
    QLabel *m_voidedText;
    Button *m_reprint;
    Button *m_pdf;
    Button *m_return;
    Button *m_void;
};

} // namespace ks
