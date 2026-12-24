#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QComboBox;
class QFrame;
class QLabel;
class QStackedWidget;

namespace ks {

class Button;
class EmptyState;
class Field;
class MoneyEdit;
class QtyEdit;
class SearchField;
class Segmented;
class TablePanel;

// Barang masuk, koreksi, dan riwayat stok. Hanya untuk Pemilik.
class StockScreen : public Screen
{
    Q_OBJECT
public:
    explicit StockScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override;
    void retranslate() override;
    bool isDirty() const override;
    bool canLeave() override;
    bool acceptsScan() const override { return true; }
    void scan(const QString &code) override; // memilih barangnya, beserta satuan yang punya barcode itu

private:
    enum class Mode { Receive, Correct, History };

    QWidget *buildSheet();
    QWidget *buildReceive();
    QWidget *buildCorrect();
    void setMode(Mode mode);
    void searchChanged();
    void searchEntered();
    void fillHistory();
    void loadMore();
    void showMoves();
    void choose(qint64 itemId, std::optional<qint64> unitId = {});
    void reset(); // belum ada barang yang dipilih
    void sync();  // teks yang mengikuti isian
    const ItemUnit &unit() const;
    std::optional<Rupiah> totalCost() const; // kosong kalau belum diisi
    bool save();
    bool receive();
    bool correct();
    bool refuse(QWidget *editor, const Error &error);
    bool askAgain(QWidget *editor); // kursornya kembali ke isian itu
    void saved(const QString &message);

    AppContext &m_context;
    Mode m_mode = Mode::Receive;
    std::optional<Item> m_item;
    QList<StockMove> m_moves;
    bool m_more = false; // masih ada yang lebih lama

    QLabel *m_title;
    Segmented *m_modes;
    SearchField *m_search;
    QStackedWidget *m_lists;
    TablePanel *m_history;
    TablePanel *m_choices;

    QFrame *m_sheet;
    QStackedWidget *m_pages;
    EmptyState *m_nothing;
    QLabel *m_sheetTitle;
    QLabel *m_name;
    QLabel *m_current;
    QStackedWidget *m_forms;
    Field *m_qtyField;
    QtyEdit *m_qty;
    Segmented *m_unit;
    Field *m_costField;
    MoneyEdit *m_cost;
    Segmented *m_costMode;
    Field *m_actualField;
    QtyEdit *m_actual;
    Field *m_unitCostField;
    MoneyEdit *m_unitCost;
    Field *m_reasonField;
    QComboBox *m_reason;
    Field *m_noteField;
    QLineEdit *m_note;
    QFrame *m_effectBox;
    QLabel *m_effect;
    QFrame *m_warningBox;
    QLabel *m_warning;
    QLabel *m_error;
    Button *m_save;
    Button *m_back;
};

} // namespace ks
