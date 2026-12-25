#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QLabel;
class QScrollArea;
class QStackedWidget;

namespace ks {

class Button;
class EmptyState;
class SearchField;
class TablePanel;

// Pelanggan dan sisa kasbonnya di kiri; riwayat, cicilan, dan koreksi satu pelanggan di kanan.
class DebtsScreen : public Screen
{
    Q_OBJECT
public:
    explicit DebtsScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override; // semua pelanggan, dan yang pertama terbuka
    void retranslate() override;

private:
    QWidget *buildSheet();
    void fill();
    void show(std::optional<qint64> id);
    void showEntries();
    void addCustomer();
    void editChosen();
    void receive();
    void correct();

    AppContext &m_context;
    std::optional<Customer> m_customer; // yang sedang tampil

    QLabel *m_title;
    Button *m_new;
    SearchField *m_search;
    TablePanel *m_list;
    QLabel *m_summary;
    QStackedWidget *m_pages;
    EmptyState *m_nothing;
    QLabel *m_name;
    QLabel *m_phone;
    Button *m_edit;
    QLabel *m_balanceLabel;
    QLabel *m_balance;
    QLabel *m_entriesTitle;
    QScrollArea *m_entries;
    Button *m_pay;
    Button *m_correct;
};

} // namespace ks
