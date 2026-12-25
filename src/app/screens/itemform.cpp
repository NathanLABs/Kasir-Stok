#include "app/screens/itemform.h"

#include "app/dialogs/confirm.h"
#include "app/dialogs/pack.h"
#include "app/ui/controls.h"
#include "app/ui/emptystate.h"
#include "app/ui/flowlayout.h"
#include "app/ui/theme.h"
#include "app/ui/toast.h"

#include <QComboBox>
#include <QGridLayout>
#include <QScrollBar>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

namespace {

constexpr int kPriceWidth = 124; // muat sampai 999.999.999; harga yang kehilangan digit depannya terbaca sebagai harga lain

bool sameUnits(const QList<ItemUnit> &a, const QList<ItemUnit> &b)
{
    return std::equal(a.begin(), a.end(), b.begin(), b.end(), [](const ItemUnit &x, const ItemUnit &y) {
        return x.name == y.name && x.factor == y.factor && x.price == y.price && x.barcode == y.barcode;
    });
}

QHBoxLayout *sideBySide(QWidget *left, int leftShare, QWidget *right, int rightShare)
{
    auto *row = new QHBoxLayout;
    row->setSpacing(12);
    for (const auto &[widget, share] : {std::pair(left, leftShare), std::pair(right, rightShare)}) {
        widget->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Preferred);
        row->addWidget(widget, share, Qt::AlignTop);
    }
    return row;
}

} // namespace

ItemForm::ItemForm(AppContext &context, QWidget *parent)
    : QFrame(parent), m_context(context), m_pages(new QStackedWidget(this)), m_nothing(new EmptyState)
{
    setProperty("panel", "sheet");
    setFixedWidth(440);
    m_pages->addWidget(m_nothing);
    m_pages->addWidget(buildForm());
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 18, 22, 20);
    layout->addWidget(m_pages);
    retranslate();
}

QWidget *ItemForm::buildForm()
{
    auto *page = new QWidget;
    m_title = makeLabel({}, "title");
    m_archive = new Button;
    m_archive->setObjectName(u"form.archive"_s);
    auto *head = new QHBoxLayout;
    head->addWidget(m_title, 1);
    head->addWidget(m_archive);

    m_name = new QLineEdit;
    m_name->setObjectName(u"form.name"_s);
    m_name->setMaxLength(80);
    m_nameField = new Field({}, m_name);
    m_category = new ComboBox;
    m_category->setObjectName(u"form.category"_s);
    m_categoryField = new Field({}, m_category);

    m_barcode = new QLineEdit;
    m_barcode->setObjectName(u"form.barcode"_s);
    m_barcode->setMaxLength(48);
    m_barcodeField = new Field({}, m_barcode);
    m_low = new QtyEdit;
    m_low->setObjectName(u"form.low"_s);
    m_low->setZeroAllowed(true); // nol: tidak diingatkan
    m_low->setPlaceholderText(u"0"_s);
    m_lowField = new Field({}, m_low);
    m_note = makeLabel({}, "soft");
    m_note->setWordWrap(true);

    auto *content = new QWidget;
    auto *fields = new QVBoxLayout(content);
    fields->setContentsMargins(0, 0, 4, 0);
    fields->setSpacing(10);
    fields->addLayout(sideBySide(m_nameField, 3, m_categoryField, 2));
    fields->addWidget(buildUnits());
    fields->addLayout(sideBySide(m_barcodeField, 1, m_lowField, 1));
    fields->addWidget(m_note);
    fields->addStretch();

    m_error = makeLabel({}, "error");
    m_error->setWordWrap(true);
    m_error->hide();
    m_save = new Button({}, nullptr, Button::Kind::Main);
    m_save->setObjectName(u"form.save"_s);
    m_back = new Button;
    m_back->setObjectName(u"form.back"_s);
    auto *actions = new QHBoxLayout;
    actions->setSpacing(10);
    for (auto *button : {m_save, m_back})
        button->setFixedHeight(50);
    m_save->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    actions->addWidget(m_save, 1);
    actions->addWidget(m_back);

    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(10);
    layout->addLayout(head);
    m_scroll = makeScroll(content);
    layout->addWidget(m_scroll, 1);
    layout->addWidget(m_error);
    layout->addLayout(actions);

    connect(m_archive, &QPushButton::clicked, this, &ItemForm::archiveRequested);
    connect(m_save, &QPushButton::clicked, this, [this] { save(); });
    connect(m_back, &QPushButton::clicked, this, &ItemForm::closeRequested);
    connect(m_name, &QLineEdit::textChanged, this, [this] { m_nameField->setError({}); });
    connect(m_barcode, &QLineEdit::textChanged, this, [this] { m_barcodeField->setError({}); });
    connect(m_low, &QLineEdit::textChanged, this, [this] { m_lowField->setError({}); });
    connect(m_unitName, &QLineEdit::textChanged, this, [this] {
        m_unitField->setError({});
        sync();
    });
    connect(m_price, &QLineEdit::textChanged, this, [this] {
        m_priceError->hide();
        sync();
    });
    connect(m_kind, &Segmented::changed, this, [this](int index) {
        // Isi dus dalam pcs tidak berlaku untuk kiloan. Disimpan dulu, siapa tahu hanya salah pilih.
        m_otherPacks[m_shownKind] = m_packs;
        m_otherUnits[m_shownKind] = unitName();
        m_packs = m_otherPacks.take(SellKind(index));
        {
            const QSignalBlocker quiet(m_unitName); // baris kemasan yang lama masih ada sampai showKind()
            m_unitName->setText(m_otherUnits.take(SellKind(index)));
        }
        m_typedUnit = true;
        showKind(SellKind(index));
        m_typedUnit = false;
    });
    connect(m_addPack, &QPushButton::clicked, this, [this] { editPack(-1); });
    // Enter pindah ke isian berikutnya, supaya scan barcode atau Enter yang tertekan tidak menyimpan.
    connect(m_name, &QLineEdit::returnPressed, m_price, qOverload<>(&QWidget::setFocus));
    connect(m_price, &QLineEdit::returnPressed, this, &ItemForm::afterPrice);
    connect(m_barcode, &QLineEdit::returnPressed, m_low, qOverload<>(&QWidget::setFocus));
    connect(m_low, &QLineEdit::returnPressed, m_save, qOverload<>(&QWidget::setFocus));
    return page;
}

QWidget *ItemForm::buildUnits()
{
    auto *box = new QWidget;
    m_kindLabel = makeLabel({}, "caption");
    m_kind = new Segmented;
    m_kind->setObjectName(u"form.kind"_s);
    m_units = new QWidget;
    m_units->setObjectName(u"form.units"_s);
    new FlowLayout(m_units, 6);
    m_unitName = new QLineEdit;
    m_unitName->setObjectName(u"form.unitName"_s);
    m_unitName->setMaxLength(20);
    m_unitField = new Field({}, m_unitName);
    m_locked = makeLabel({}, "note");
    m_locked->setWordWrap(true);

    auto *prices = makePanel("quiet");
    m_grid = new QGridLayout(prices);
    m_grid->setContentsMargins(10, 6, 10, 6);
    m_grid->setHorizontalSpacing(10);
    m_grid->setVerticalSpacing(4);
    m_grid->setColumnStretch(1, 1);
    for (int column = 0; column < 4; ++column) {
        m_heads << makeLabel({}, "caption");
        m_heads.last()->setAlignment((column < 2 ? Qt::AlignLeft : Qt::AlignRight) | Qt::AlignVCenter);
        m_grid->addWidget(m_heads.last(), 0, column);
    }
    m_baseUnit = makeLabel({}, "strong");
    m_baseUnit->setWordWrap(true);
    m_baseNote = makeLabel({}, "soft");
    m_baseNote->setWordWrap(true); // dua baris kalau nama kemasan dan untungnya panjang
    m_baseProfit = makeLabel({}, "soft");
    m_baseProfit->setObjectName(u"form.profit.0"_s);
    m_baseProfit->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    m_price = new MoneyEdit;
    m_price->setObjectName(u"form.price"_s);
    m_price->setPlaceholderText(u"0"_s);
    m_price->setFixedWidth(kPriceWidth);
    m_price->setProperty("size", "small");
    int column = 0;
    for (auto *widget : {static_cast<QWidget *>(m_baseUnit), static_cast<QWidget *>(m_baseNote), static_cast<QWidget *>(m_baseProfit),
                         static_cast<QWidget *>(m_price)})
        m_grid->addWidget(widget, 1, column++);
    m_addPack = new Button({}, nullptr, Button::Kind::Link);
    m_addPack->setObjectName(u"form.addPack"_s);
    m_priceError = makeLabel({}, "error");
    m_priceError->setWordWrap(true);
    m_priceError->hide();

    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(7);
    layout->addWidget(m_kindLabel);
    layout->addWidget(m_kind);
    layout->addWidget(m_units);
    layout->addWidget(m_unitField);
    layout->addWidget(m_locked);
    layout->addWidget(prices);
    layout->addWidget(m_priceError);
    return box;
}

void ItemForm::retranslate()
{
    m_nothing->setContent(tr("Pilih barang untuk mengubahnya"), tr("Atau scan barcodenya. Barang yang belum ada langsung dibuatkan formulir baru."));
    m_nameField->setLabel(tr("Nama barang"));
    m_name->setPlaceholderText(tr("Contoh: Kecap manis"));
    m_categoryField->setLabel(tr("Kategori"));
    m_kindLabel->setText(tr("Cara jual"));
    m_kind->setAccessibleName(tr("Cara jual"));
    m_kind->setOptions({tr("Hitungan"), tr("Timbangan"), tr("Takaran")});
    m_unitField->setLabel(tr("Nama satuan"));
    m_locked->setText(errorText({ErrorCode::KindLocked}));
    const QStringList heads{tr("Satuan"), tr("Isi"), tr("Untung"), tr("Harga jual")};
    for (int i = 0; i < heads.size(); ++i)
        m_heads[i]->setText(heads[i]);
    m_baseNote->setText(tr("satuan dasar"));
    m_barcode->setPlaceholderText(tr("Scan di sini"));
    m_save->setLabel(tr("Simpan barang"));
    m_back->setLabel(tr("Kembali"));
    if (isOpen()) {
        const auto current = draft(); // yang sudah diketik tidak hilang waktu bahasanya diganti
        const auto clean = m_clean;
        load(current);
        m_clean = clean;
    }
}

void ItemForm::refreshCategories()
{
    const auto chosen = m_category->currentData();
    const QSignalBlocker quiet(m_category);
    m_category->clear();
    for (const auto &c : m_context.catalog().categories())
        m_category->addItem(c.name, c.id);
    m_category->setCurrentIndex(qMax(0, m_category->findData(chosen)));
}

void ItemForm::startNew(const QString &barcode)
{
    m_mode = Mode::New;
    m_item.reset();
    refreshCategories();
    ItemDraft fresh;
    fresh.categoryId = m_category->findData(m_lastCategory) >= 0 ? m_lastCategory : m_category->itemData(0).toLongLong();
    fresh.units = {ItemUnit{0, tr("pcs"), 1000, true, 0, {}}};
    load(fresh);
    m_scroll->verticalScrollBar()->setValue(0);
    m_clean = draft();
    if (!barcode.isEmpty())
        setBarcode(barcode);
    m_name->setFocus();
}

void ItemForm::edit(qint64 id)
{
    m_item = m_context.catalog().item(id);
    if (!m_item) {
        clear();
        return;
    }
    m_mode = Mode::Edit;
    refreshCategories();
    load({m_item->id, m_item->name, m_item->categoryId, m_item->kind, m_item->lowQty, m_item->units});
    m_scroll->verticalScrollBar()->setValue(0);
    m_clean = draft();
}

void ItemForm::clear()
{
    m_mode = Mode::Closed;
    m_item.reset();
    m_pages->setCurrentIndex(0);
}

void ItemForm::load(const ItemDraft &draft)
{
    const auto &base = draft.units.first();
    m_loading = true; // baris kemasan yang lama masih ada sampai showKind() di bawah
    m_packs = draft.units.sliced(1);
    m_otherPacks.clear();
    m_otherUnits.clear();
    m_name->setText(draft.name);
    m_name->setCursorPosition(0);
    m_category->setCurrentIndex(qMax(0, m_category->findData(draft.categoryId)));
    m_kind->setCurrent(int(draft.kind));
    m_unitName->setText(base.name);
    m_barcode->setText(base.barcode);
    if (base.price > 0)
        m_price->setValue(base.price);
    else
        m_price->clear();
    m_low->setKind(draft.kind);
    if (draft.lowQty > 0)
        m_low->setValue(draft.lowQty);
    else
        m_low->clear();
    m_loading = false;
    showKind(draft.kind);
    clearErrors();
    m_pages->setCurrentIndex(1);
}

void ItemForm::showKind(SellKind kind)
{
    m_shownKind = kind;
    m_low->setKind(kind);
    rebuildUnits();
    rebuildPacks();
    sync();
}

void ItemForm::rebuildUnits()
{
    for (auto *chip : std::exchange(m_unitChips, {}))
        delete chip;
    auto names = kind() == SellKind::Count
        ? QStringList{tr("pcs"), tr("bungkus"), tr("botol"), tr("renceng"), tr("tabung"), tr("galon"), tr("batang"), tr("Lainnya", "satuan")}
        : kind() == SellKind::Weight ? QStringList{tr("kg"), tr("ons"), tr("gram")}
                                     : QStringList{tr("liter"), tr("ml")};
    const bool canBeOther = kind() == SellKind::Count;
    // Barang lama bisa memakai nama satuan dari bahasa lain. Namanya ditampilkan apa adanya, tidak diganti diam-diam.
    if (!canBeOther && m_item && m_item->kind == kind() && !names.contains(m_unitName->text()))
        names.prepend(m_unitName->text());
    int chosen = int(names.indexOf(m_unitName->text()));
    if (chosen < 0 || (canBeOther && chosen == names.size() - 1))
        chosen = canBeOther && (m_item || m_typedUnit) && !m_unitName->text().isEmpty() ? int(names.size()) - 1 : 0;
    for (int i = 0; i < names.size(); ++i) {
        auto *chip = new Button(names[i], m_units, Button::Kind::SmallChip);
        chip->setChipColor(theme::color(Token::Background));
        chip->setChecked(i == chosen);
        m_units->layout()->addWidget(chip);
        chip->show();
        m_unitChips << chip;
        const bool other = canBeOther && i == names.size() - 1;
        connect(chip, &QPushButton::clicked, this, [this, i, other] {
            for (int j = 0; j < m_unitChips.size(); ++j)
                m_unitChips[j]->setChecked(j == i);
            m_unitField->setVisible(other);
            if (other) {
                m_unitName->clear();
                m_unitName->setFocus();
            }
            sync();
        });
    }
    m_unitField->setVisible(canBeOther && chosen == names.size() - 1);
    m_units->updateGeometry();
}

void ItemForm::rebuildPacks()
{
    for (const auto &row : std::exchange(m_packRows, {})) {
        for (auto *widget : row.widgets) {
            widget->hide();
            widget->setEnabled(false);
            widget->setObjectName({});
            widget->deleteLater(); // bisa dipanggil dari tombol di barisnya sendiri
        }
    }
    m_grid->removeWidget(m_addPack);
    for (int i = 0; i < m_packs.size(); ++i) {
        auto *name = new Button(m_packs[i].name, nullptr, Button::Kind::Link);
        name->setObjectName(u"form.pack.%1"_s.arg(i + 1));
        name->setMinimumWidth(52); // nama yang panjang disingkat, supaya isian harganya tetap utuh
        name->setToolTip(m_packs[i].name.toHtmlEscaped());
        connect(name, &QPushButton::clicked, this, [this, i] { editPack(i); });
        auto *size = makeLabel({}, "soft");
        size->setObjectName(u"form.packSize.%1"_s.arg(i + 1));
        size->setWordWrap(true);
        auto *profit = makeLabel({}, "soft");
        profit->setObjectName(u"form.profit.%1"_s.arg(i + 1));
        profit->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        auto *price = new MoneyEdit;
        price->setObjectName(u"form.packPrice.%1"_s.arg(i + 1));
        price->setFixedWidth(kPriceWidth);
        price->setProperty("size", "small");
        price->setValue(m_packs[i].price);
        connect(price, &QLineEdit::textChanged, this, [this, i, price] {
            m_packs[i].price = price->value();
            m_priceError->hide();
            sync();
        });
        connect(price, &QLineEdit::returnPressed, this, &ItemForm::afterPrice);
        const PackRow row{{name, size, profit, price}, profit, price};
        for (int column = 0; column < row.widgets.size(); ++column)
            m_grid->addWidget(row.widgets[column], i + 2, column);
        m_packRows << row;
    }
    m_grid->addWidget(m_addPack, int(m_packs.size()) + 2, 0, 1, 4);
}

SellKind ItemForm::kind() const
{
    return SellKind(m_kind->current());
}

QString ItemForm::unitName() const
{
    for (int i = 0; i < m_unitChips.size(); ++i) {
        if (m_unitChips[i]->isChecked())
            return m_shownKind == SellKind::Count && i == m_unitChips.size() - 1 ? m_unitName->text().simplified() : m_unitChips[i]->label();
    }
    return m_unitName->text().simplified();
}

Rupiah ItemForm::costOf(const ItemUnit &unit) const
{
    return m_item && m_item->hasCost ? mulDivRound(m_item->averageCost, unit.factor, 1000) : 0;
}

void ItemForm::sync()
{
    if (m_loading)
        return;
    const auto unit = unitName().isEmpty() ? tr("satuan") : unitName();
    const bool locked = m_item && m_item->hasHistory;
    const bool archived = m_item && m_item->archived;
    m_title->setText(isNew() ? tr("Barang baru") : archived ? tr("Barang diarsipkan") : tr("Ubah barang"));
    m_archive->setVisible(!isNew());
    m_archive->setLabel(archived ? tr("Aktifkan lagi") : tr("Arsipkan"));
    m_archive->setKind(archived ? Button::Kind::Plain : Button::Kind::Danger);
    m_save->setVisible(!archived);
    for (QWidget *widget : {static_cast<QWidget *>(m_name), static_cast<QWidget *>(m_category), static_cast<QWidget *>(m_unitName),
                            static_cast<QWidget *>(m_price), static_cast<QWidget *>(m_barcode), static_cast<QWidget *>(m_low),
                            static_cast<QWidget *>(m_addPack)})
        widget->setEnabled(!archived);
    for (int i = 0; i < m_kind->count(); ++i)
        m_kind->button(i)->setEnabled(!archived && (!locked || i == m_kind->current()));
    for (auto *chip : m_unitChips)
        chip->setEnabled(!archived && (!locked || kind() == SellKind::Count)); // 12,5 kg tidak boleh menjadi 12,5 gram
    m_locked->setVisible(locked && !archived);

    m_baseUnit->setText(unit);
    m_barcodeField->setLabel(tr("Barcode (%1)").arg(unit));
    m_lowField->setLabel(tr("Ingatkan kalau sisa (%1)").arg(unit));
    m_price->setAccessibleName(tr("Harga jual per %1").arg(unit));
    m_addPack->setLabel(tr("Tambah kemasan, misalnya %1")
                            .arg(kind() == SellKind::Count ? tr("dus") : kind() == SellKind::Weight ? tr("karung") : tr("jeriken")));

    const auto profit = [this](const ItemUnit &u) {
        if (u.price <= 0 || !m_item || !m_item->hasCost)
            return u"-"_s;
        return formatRupiah(u.price - costOf(u));
    };
    m_baseProfit->setText(profit(ItemUnit{0, unit, 1000, true, m_price->value(), {}}));
    for (int i = 0; i < m_packRows.size(); ++i) {
        static_cast<QLabel *>(m_packRows[i].widgets[1])->setText(formatQty(m_packs[i].factor) + u' ' + unit);
        m_packRows[i].profit->setText(profit(m_packs[i]));
        m_packRows[i].price->setAccessibleName(tr("Harga jual per %1").arg(m_packs[i].name));
        m_packRows[i].price->setEnabled(!archived);
        m_packRows[i].widgets[0]->setEnabled(!archived);
    }

    if (isNew())
        m_note->setText(tr("Isi stok awal dan harga modalnya lewat menu Stok setelah barang disimpan."));
    else if (m_item && m_item->hasCost)
        m_note->setText(tr("Stok %1 %2, modal rata-rata %3 per %2. Keduanya berubah otomatis saat barang masuk.")
                            .arg(formatQty(m_item->stockQty), m_item->base().name, formatRupiah(m_item->averageCost)));
    else if (m_item)
        m_note->setText(tr("Stoknya belum diisi. Catat barang masuk lewat menu Stok, sekalian harga modalnya."));
}

ItemDraft ItemForm::draft() const
{
    ItemDraft d;
    if (m_item)
        d.id = m_item->id;
    d.name = m_name->text().simplified();
    d.categoryId = m_category->currentData().toLongLong();
    d.kind = kind();
    d.lowQty = m_low->text().isEmpty() ? 0 : m_low->value().value_or(-1);
    d.units = {ItemUnit{m_item ? m_item->base().id : 0, unitName(), 1000, true, m_price->value(), m_barcode->text().simplified()}};
    d.units << m_packs;
    return d;
}

bool ItemForm::isDirty() const
{
    if (!isOpen() || (m_item && m_item->archived))
        return false;
    const auto now = draft();
    return now.name != m_clean.name || now.categoryId != m_clean.categoryId || now.kind != m_clean.kind || now.lowQty != m_clean.lowQty
        || !sameUnits(now.units, m_clean.units);
}

QString ItemForm::itemName() const
{
    return m_item ? m_item->name : m_name->text().simplified();
}

void ItemForm::clearErrors()
{
    for (auto *field : {m_nameField, m_unitField, m_barcodeField, m_lowField})
        field->setError({});
    m_priceError->hide();
    m_error->hide();
}

bool ItemForm::refuse(Field *field, QWidget *editor, const Error &error)
{
    field->setError(errorText(error));
    editor->setFocus();
    if (auto *edit = qobject_cast<QLineEdit *>(editor))
        edit->selectAll();
    return false;
}

bool ItemForm::refusePrice(QLineEdit *editor, const Error &error)
{
    m_priceError->setText(errorText(error));
    m_priceError->show();
    if (editor) {
        editor->setFocus();
        editor->selectAll();
    }
    reveal(m_priceError);
    return false;
}

bool ItemForm::confirmBelowCost(const ItemDraft &d)
{
    QStringList losses;
    for (const auto &unit : d.units) {
        const auto before = std::find_if(m_clean.units.begin(), m_clean.units.end(), [&](const ItemUnit &u) { return u.name == unit.name; });
        const bool samePrice = before != m_clean.units.end() && before->price == unit.price;
        if (!samePrice && costOf(unit) > unit.price)
            losses << tr("Modal rata-rata %1 per %2, tapi dijual %3.").arg(formatRupiah(costOf(unit)), unit.name, formatRupiah(unit.price));
    }
    return losses.isEmpty()
        || confirm(this, tr("Harga jual di bawah modal"), losses.join(u'\n') + u' ' + tr("Tetap simpan?"), tr("Tetap simpan"));
}

bool ItemForm::save()
{
    if (!isOpen())
        return true;
    clearErrors();
    const auto d = draft();
    if (d.name.isEmpty())
        return refuse(m_nameField, m_name, {ErrorCode::NameRequired});
    if (d.units.first().name.isEmpty())
        return refuse(m_unitField, m_unitName, {ErrorCode::NameRequired});
    if (d.lowQty < 0)
        return refuse(m_lowField, m_low, {ErrorCode::InvalidQty});
    for (int i = 0; i < d.units.size(); ++i) {
        auto *editor = i == 0 ? m_price : m_packRows[i - 1].price;
        if (d.units[i].price <= 0)
            return refusePrice(editor, {ErrorCode::PriceRequired});
        if (d.units[i].price > kMaxPrice)
            return refusePrice(editor, {ErrorCode::PriceTooHigh});
    }
    if (!confirmBelowCost(d))
        return false;

    const bool fresh = isNew();
    const auto stored = m_context.catalog().saveItem(d, m_context.actor());
    if (stored.ok()) {
        m_lastCategory = d.categoryId;
        m_clean = d;
        emit saved(stored.value(), fresh);
        return true;
    }
    const auto &error = stored.error();
    if (error.code == ErrorCode::NameTaken)
        return error.args.value(0).compare(d.name, Qt::CaseInsensitive) == 0 ? refuse(m_nameField, m_name, error) : refusePrice(nullptr, error);
    if (error.code == ErrorCode::BarcodeTaken) {
        const auto hit = m_context.catalog().findBarcode(d.units.first().barcode);
        const bool base = hit && hit->itemId != d.id.value_or(0);
        return base || m_packs.isEmpty() ? refuse(m_barcodeField, m_barcode, error) : refusePrice(nullptr, error);
    }
    m_error->setText(errorText(error));
    m_error->show();
    return false;
}

bool ItemForm::wantsBarcode(const QString &code) const
{
    if (!isOpen())
        return false;
    if (m_barcode->hasFocus())
        return true;
    const auto filled = m_barcode->text().simplified();
    return isNew() && (filled.isEmpty() || filled == code.simplified() || (m_name->text().isEmpty() && m_price->isBlank()));
}

void ItemForm::afterPrice()
{
    // Barcode yang sudah terisi dilewati, supaya scan barang berikutnya tidak menggantikannya.
    (m_barcode->text().isEmpty() ? static_cast<QLineEdit *>(m_barcode) : m_low)->setFocus();
}

void ItemForm::setBarcode(const QString &code)
{
    m_barcode->setText(code);
    // Ketahuan sekarang, bukan setelah semua isian lain selesai diketik.
    if (const auto hit = m_context.catalog().findBarcode(code); hit && !hit->archived && hit->itemId != itemId().value_or(0)) {
        if (const auto owner = m_context.catalog().item(hit->itemId))
            m_barcodeField->setError(errorText({ErrorCode::BarcodeTaken, {owner->name}}));
    } else if (m_barcode->hasFocus()) {
        m_low->setFocus(); // scan berikutnya milik barang lain, jadi tidak menggantikan yang ini
    }
}

void ItemForm::editPack(int index)
{
    QStringList taken{unitName()};
    for (int i = 0; i < m_packs.size(); ++i) {
        if (i != index)
            taken << m_packs[i].name;
    }
    const auto choice = askPack(this, kind(), unitName().isEmpty() ? tr("satuan") : unitName(),
                                index >= 0 ? std::optional(m_packs[index]) : std::nullopt, taken);
    if (!choice)
        return;
    if (choice->removed)
        m_packs.removeAt(index);
    else if (index >= 0)
        m_packs[index] = choice->unit;
    else
        m_packs << choice->unit;
    m_priceError->hide();
    rebuildPacks();
    sync();
}

void ItemForm::toggleArchive()
{
    if (!m_item)
        return;
    const bool archive = !m_item->archived;
    const auto done = m_context.catalog().setArchived(m_item->id, archive, m_context.actor());
    if (!done.ok()) {
        m_error->setText(errorText(done.error()));
        m_error->show();
        return;
    }
    toast(this, (archive ? tr("%1 diarsipkan. Riwayat penjualannya tetap ada.") : tr("%1 aktif lagi dan tampil di rak.")).arg(m_item->name));
    emit archiveChanged(m_item->id);
}

} // namespace ks
