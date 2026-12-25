#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QLabel;

namespace ks {

class Button;
class ItemForm;
class SearchField;
class TablePanel;

// Daftar barang di kiri dan formulirnya di kanan. Hanya untuk Pemilik.
class ItemsScreen : public Screen
{
    Q_OBJECT
public:
    explicit ItemsScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override;
    void retranslate() override;
    bool isDirty() const override;
    bool canLeave() override; // bertanya kalau ada perubahan yang belum disimpan
    bool acceptsScan() const override { return true; }
    void scan(const QString &code) override; // membuka barangnya, atau formulir baru kalau belum ada

    void startNew(const QString &barcode = {});

private:
    void setFilter(ItemFilter filter);
    void fill();
    void open(qint64 id); // tampilkan di daftar dan di formulir
    void categories();
    void searchNext(); // selesai di formulir: yang berikutnya mencari atau scan barang lain

    AppContext &m_context;
    ItemFilter m_filter = ItemFilter::All;
    QLabel *m_title;
    QLabel *m_count;
    Button *m_categories;
    Button *m_new;
    SearchField *m_search;
    QList<Button *> m_filters;
    TablePanel *m_list;
    ItemForm *m_form;
};

} // namespace ks
