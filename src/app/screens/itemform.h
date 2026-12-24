#pragma once

#include "app/appcontext.h"

#include <QFrame>

class QComboBox;
class QGridLayout;
class QLabel;
class QLineEdit;
class QScrollArea;
class QStackedWidget;

namespace ks {

class Button;
class EmptyState;
class Field;
class MoneyEdit;
class QtyEdit;
class Segmented;

// Lembar kanan layar Barang: barang baru, atau barang yang sedang diubah.
class ItemForm : public QFrame
{
    Q_OBJECT
public:
    explicit ItemForm(AppContext &context, QWidget *parent = nullptr);

    void startNew(const QString &barcode = {});
    void edit(qint64 id);
    void clear(); // tidak ada barang yang dibuka

    bool isOpen() const { return m_mode != Mode::Closed; }
    bool isNew() const { return m_mode == Mode::New; }
    bool isDirty() const;
    std::optional<qint64> itemId() const { return m_item ? std::optional(m_item->id) : std::nullopt; }
    QString itemName() const;
    bool save(); // false: ada isian yang harus dibetulkan dulu

    bool wantsBarcode(const QString &code) const; // salah: barang lain, jadi yang ini disimpan atau dibuang dulu
    void setBarcode(const QString &code);
    void toggleArchive();
    void refreshCategories();
    void retranslate();

signals:
    void saved(qint64 id, bool isNew);
    void archiveRequested();
    void archiveChanged(qint64 id);
    void closeRequested();

private:
    enum class Mode { Closed, New, Edit };

    QWidget *buildForm();
    QWidget *buildUnits();
    void load(const ItemDraft &draft);
    void showKind(SellKind kind);
    void rebuildUnits();
    void rebuildPacks();
    void sync(); // teks yang mengikuti satuan, untung, dan keadaan terkunci
    void clearErrors();
    void afterPrice(); // Enter di isian harga
    bool refuse(Field *field, QWidget *editor, const Error &error);
    bool refusePrice(QLineEdit *editor, const Error &error);
    bool confirmBelowCost(const ItemDraft &draft);
    void editPack(int index); // -1: kemasan baru
    SellKind kind() const;
    QString unitName() const;
    Rupiah costOf(const ItemUnit &unit) const;
    ItemDraft draft() const;

    AppContext &m_context;
    Mode m_mode = Mode::Closed;
    std::optional<Item> m_item;
    ItemDraft m_clean; // isian waktu dibuka
    QList<ItemUnit> m_packs;
    QHash<SellKind, QList<ItemUnit>> m_otherPacks; // kemasan untuk cara jual yang tidak sedang dipilih
    QHash<SellKind, QString> m_otherUnits;         // begitu juga nama satuannya
    SellKind m_shownKind = SellKind::Count;
    QString m_barcodeWanted;
    qint64 m_lastCategory = 0;
    bool m_loading = false; // isiannya sedang diganti satu per satu
    bool m_typedUnit = false; // satuannya pernah diketik sendiri, jadi bukan nama dari bahasa lain

    QStackedWidget *m_pages;
    QScrollArea *m_scroll;
    EmptyState *m_nothing;
    QLabel *m_title;
    Button *m_archive;
    Field *m_nameField;
    QLineEdit *m_name;
    Field *m_categoryField;
    QComboBox *m_category;
    QLabel *m_kindLabel;
    Segmented *m_kind;
    QWidget *m_units;
    QList<Button *> m_unitChips;
    Field *m_unitField;
    QLineEdit *m_unitName;
    QLabel *m_locked;
    QGridLayout *m_grid;
    QList<QLabel *> m_heads;
    QLabel *m_baseUnit;
    QLabel *m_baseNote;
    QLabel *m_baseProfit;
    MoneyEdit *m_price;
    struct PackRow
    {
        QList<QWidget *> widgets;
        QLabel *profit;
        MoneyEdit *price;
    };
    QList<PackRow> m_packRows;
    Button *m_addPack;
    QLabel *m_priceError;
    Field *m_barcodeField;
    QLineEdit *m_barcode;
    Field *m_lowField;
    QtyEdit *m_low;
    QLabel *m_note;
    QLabel *m_error;
    Button *m_save;
    Button *m_back;
};

} // namespace ks
