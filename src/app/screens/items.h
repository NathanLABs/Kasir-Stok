#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QLabel;

namespace ks {

class Button;
class ExportButton;
class ItemForm;
class SearchField;
class TablePanel;

class ItemsScreen : public Screen
{
    Q_OBJECT
public:
    explicit ItemsScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override;
    void retranslate() override;
    bool isDirty() const override;
    bool canLeave() override;
    bool acceptsScan() const override { return true; }
    void scan(const QString &code) override;

    void startNew(const QString &barcode = {});

private:
    void setFilter(ItemFilter filter);
    void fill();
    void open(qint64 id);
    void categories();
    void searchNext();

    AppContext &m_context;
    ItemFilter m_filter = ItemFilter::All;
    QLabel *m_title;
    QLabel *m_count;
    Button *m_categories;
    ExportButton *m_export;
    Button *m_new;
    SearchField *m_search;
    QList<Button *> m_filters;
    TablePanel *m_list;
    ItemForm *m_form;
};

} // namespace ks
