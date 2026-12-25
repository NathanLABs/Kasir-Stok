#include "app/screens/items.h"

#include "app/dialogs/category.h"
#include "app/dialogs/unsaved.h"
#include "app/export/exportbutton.h"
#include "app/images.h"
#include "app/screens/itemform.h"
#include "app/ui/controls.h"
#include "app/ui/emptystate.h"
#include "app/ui/table.h"
#include "app/ui/theme.h"
#include "app/ui/toast.h"
#include "core/reporttables.h"

#include <QApplication>
#include <QDesktopServices>
#include <QDir>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QStandardPaths>
#include <QUrl>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

ItemsScreen::ItemsScreen(AppContext &context, QWidget *parent)
    : Screen(parent), m_context(context), m_title(makeLabel({}, "title", this)), m_count(makeLabel({}, "soft", this)),
      m_categories(new Button({}, this, Button::Kind::White)), m_import(new Button({}, this, Button::Kind::White)),
      m_new(new Button({}, this, Button::Kind::Main)),
      m_search(new SearchField(SearchField::Look::Small, {}, this)), m_list(new TablePanel(this)), m_form(new ItemForm(context, this))
{
    m_categories->setObjectName(u"items.categories"_s);
    m_import->setObjectName(u"items.import"_s);
    m_importHooks = {[this] {
                         const auto folder = QDir(preparationDir()).exists() ? preparationDir() : QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation);
                         return QFileDialog::getOpenFileName(this, {}, folder, u"Excel, CSV (*.xlsx *.csv *.xls)"_s);
                     },
                     [](const QString &folder) {
                         QDir().mkpath(folder);
                         QDesktopServices::openUrl(QUrl::fromLocalFile(folder));
                     }};
    m_export = new ExportButton(m_context.exporter(), [this] {
        const auto items = itemTable(m_context.catalog());
        return ExportButton::Content{items.name, items.name, m_context.clock().now().date().toString(Qt::ISODate), {items}};
    }, this);
    m_export->setObjectName(u"items.export"_s);
    m_new->setObjectName(u"items.new"_s);
    m_search->edit()->setObjectName(u"items.search"_s);
    m_list->table()->setObjectName(u"items.table"_s);

    auto *head = new QHBoxLayout;
    head->setSpacing(8);
    head->addWidget(m_title);
    head->addWidget(m_count);
    head->addStretch();
    head->addWidget(m_categories);
    head->addWidget(m_import);
    head->addWidget(m_export);
    head->addWidget(m_new);
    auto *tools = new QHBoxLayout;
    tools->setSpacing(8);
    tools->addWidget(m_search, 1);
    tools->addSpacing(2);
    for (int i = 0; i < 4; ++i) {
        auto *chip = new Button({}, this, Button::Kind::Chip);
        chip->setObjectName(u"items.filter.%1"_s.arg(i));
        connect(chip, &QPushButton::clicked, this, [this, i] { setFilter(ItemFilter(i)); });
        tools->addWidget(chip);
        m_filters << chip;
    }
    auto *left = new QVBoxLayout;
    left->setContentsMargins(20, 18, 20, 18);
    left->setSpacing(14);
    left->addLayout(head);
    left->addLayout(tools);
    left->addWidget(m_list, 1);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addLayout(left, 1);
    layout->addWidget(m_form);

    connect(m_categories, &QPushButton::clicked, this, &ItemsScreen::categories);
    connect(m_import, &QPushButton::clicked, this, &ItemsScreen::import);
    connect(m_new, &QPushButton::clicked, this, [this] {
        if (canLeave())
            startNew();
    });
    connect(m_list->empty(), &EmptyState::actionClicked, m_new, &QPushButton::click);
    connect(m_search->edit(), &QLineEdit::textChanged, this, &ItemsScreen::fill);
    connect(m_list->table(), &DataTable::picked, this, [this](qint64 id) {
        if (id == m_form->itemId())
            return;
        if (canLeave())
            m_form->edit(id);
        m_list->table()->select(m_form->itemId());
    });
    connect(m_form, &ItemForm::closeRequested, this, [this] {
        if (!canLeave())
            return;
        const auto before = m_form->isNew() ? m_list->table()->selected() : std::nullopt;
        if (before)
            m_form->edit(*before);
        else
            m_form->clear();
        m_list->table()->select(before);
        searchNext();
    });
    connect(m_form, &ItemForm::saved, this, [this](qint64 id, bool isNew) {
        open(id);
        searchNext();
        toast(this, isNew ? tr("Barang disimpan. Isi stok awalnya lewat menu Stok.")
                          : tr("Barang disimpan. Harga di transaksi lama tidak ikut berubah."));
        emit stockChanged();
    });
    connect(m_form, &ItemForm::archiveRequested, this, [this] {
        if (canLeave())
            m_form->toggleArchive();
    });
    connect(m_form, &ItemForm::archiveChanged, this, [this] {
        m_form->clear();
        m_list->table()->select({});
        fill();
        emit stockChanged();
    });
    ItemsScreen::retranslate();
}

void ItemsScreen::refresh()
{
    {
        const QSignalBlocker quiet(m_search->edit());
        m_search->edit()->clear();
    }
    m_filter = ItemFilter::All;
    m_form->clear();
    m_list->table()->select({});
    fill();
    m_search->edit()->setFocus();
}

void ItemsScreen::retranslate()
{
    Screen::retranslate();
    m_title->setText(tr("Barang"));
    m_categories->setLabel(tr("Kategori", "tombol"));
    m_import->setLabel(tr("Impor"));
    m_export->retranslate();
    m_new->setLabel(tr("Tambah barang"));
    m_search->edit()->setPlaceholderText(tr("Cari nama atau barcode"));
    m_search->edit()->setAccessibleName(tr("Cari nama atau barcode"));
    const QStringList filters{tr("Semua"), tr("Menipis"), tr("Habis"), tr("Diarsipkan")};
    for (int i = 0; i < filters.size(); ++i)
        m_filters[i]->setLabel(filters[i]);
    m_list->table()->setAccessibleName(tr("Daftar barang"));
    m_list->table()->setColumns({{tr("Nama barang")},
                                 {tr("Kategori"), 116},
                                 {tr("Stok"), 126},
                                 {tr("Modal rata-rata"), 130, Qt::AlignRight, 720},
                                 {tr("Harga jual"), 98, Qt::AlignRight},
                                 {tr("Untung"), 80, Qt::AlignRight}});
    m_form->retranslate();
    if (m_context.user && m_context.isOwner())
        fill();
}

void ItemsScreen::setFilter(ItemFilter filter)
{
    m_filter = filter;
    fill();
}

void ItemsScreen::fill()
{
    for (int i = 0; i < m_filters.size(); ++i)
        m_filters[i]->setChecked(i == int(m_filter));
    QHash<qint64, Category> categories;
    for (const auto &c : m_context.catalog().categories())
        categories.insert(c.id, c);

    const auto text = m_search->edit()->text().simplified();
    const auto items = m_context.catalog().list(m_filter, text);
    QList<TableRow> rows;
    rows.reserve(items.size());
    for (const auto &item : items) {
        const auto category = categories.value(item.categoryId);
        const auto amount = formatQty(item.stockQty) + u' ' + item.base().name;
        const auto white = theme::color(Token::White);
        const auto stock = item.stockQty <= 0 ? TableCell{tr("Habis"), TableCell::Look::Badge, theme::color(Token::Red), white}
                           : item.isLow()     ? TableCell{tr("Sisa %1").arg(amount), TableCell::Look::Badge, theme::color(Token::Low), white}
                                              : TableCell{amount};
        rows << TableRow{item.id,
                         {{item.name, TableCell::Look::Strong},
                          {category.name, TableCell::Look::Badge, theme::categoryColor(category.color)},
                          stock,
                          {item.hasCost ? formatRupiah(item.averageCost) : u"-"_s},
                          {formatRupiah(item.base().price), TableCell::Look::Strong},
                          {item.hasCost ? formatRupiah(item.base().price - item.averageCost) : u"-"_s}}};
    }
    const bool shopIsEmpty = rows.isEmpty() && m_filter == ItemFilter::All && text.isEmpty();
    if (shopIsEmpty)
        m_list->setRows(rows, tr("Belum ada barang"), tr("Tambah satu per satu, atau impor sekaligus dari Excel."), tr("Tambah barang"));
    else if (m_filter == ItemFilter::Archived && text.isEmpty())
        m_list->setRows(rows, tr("Belum ada barang yang diarsipkan"), tr("Barang yang tidak dijual lagi bisa diarsipkan tanpa menghapus riwayatnya."));
    else
        m_list->setRows(rows, tr("Tidak ada barang yang cocok"), tr("Coba kata lain atau pilih Semua."));
    m_list->table()->select(m_form->itemId());
    m_count->setText(tr("%n barang aktif", nullptr, int(m_filter == ItemFilter::All && text.isEmpty()
                                                            ? items.size() : m_context.catalog().list(ItemFilter::All, {}).size())));
}

void ItemsScreen::open(qint64 id)
{
    m_form->edit(id);
    fill();
    if (m_list->table()->selected() != id) {
        const QSignalBlocker quiet(m_search->edit());
        m_search->edit()->clear();
        const auto item = m_context.catalog().item(id);
        setFilter(item && item->archived ? ItemFilter::Archived : ItemFilter::All);
    }
}

void ItemsScreen::startNew(const QString &barcode)
{
    m_form->startNew(barcode);
}

void ItemsScreen::searchNext()
{
    m_search->edit()->setFocus();
    m_search->edit()->selectAll();
}

bool ItemsScreen::isDirty() const
{
    return m_form->isDirty();
}

bool ItemsScreen::canLeave()
{
    if (!m_form->isDirty())
        return true;
    const auto name = m_form->itemName();
    switch (askUnsaved(this, name.isEmpty() ? tr("Simpan dulu barang baru ini?") : tr("Simpan dulu perubahan untuk %1?").arg(name))) {
    case Unsaved::Save:
        return m_form->save();
    case Unsaved::Discard:
        return true;
    case Unsaved::Stay:
        break;
    }
    return false;
}

void ItemsScreen::scan(const QString &code)
{
    if (const auto *dialog = QApplication::activeModalWidget()) {
        if (auto *barcode = dialog->findChild<QLineEdit *>(u"pack.barcode"_s))
            barcode->setText(code);
        return;
    }
    if (m_form->wantsBarcode(code)) {
        m_form->setBarcode(code);
        return;
    }
    if (!canLeave())
        return;
    if (const auto hit = m_context.catalog().findBarcode(code))
        open(hit->itemId);
    else
        startNew(code);
}

void ItemsScreen::import()
{
    if (!canLeave())
        return;
    const auto result = importItemsDialog(this, m_context, m_importHooks);
    if (!result)
        return;
    refresh();
    const auto added = tr("%n barang tersimpan", nullptr, result->added), updated = tr("%n harga diperbarui", nullptr, result->updated);
    toast(this, (result->updated == 0 ? added : result->added == 0 ? updated : added + u", "_s + updated) + u'.');
    emit stockChanged();
}

void ItemsScreen::categories()
{
    if (!editCategories(this, m_context))
        return;
    m_form->refreshCategories();
    fill();
}

} // namespace ks
