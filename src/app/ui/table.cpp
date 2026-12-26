#include "app/ui/table.h"

#include "app/ui/emptystate.h"
#include "app/ui/theme.h"

#include <QCoreApplication>
#include <QHeaderView>
#include <QKeyEvent>
#include <QLineEdit>
#include <QMouseEvent>
#include <QPainter>
#include <QPainterPath>
#include <QScrollBar>
#include <QStackedWidget>
#include <QStyledItemDelegate>
#include <QVBoxLayout>

#include <utility>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

namespace {

constexpr int kRowHeight = 46;
constexpr int kHeaderHeight = 38;
constexpr int kPadding = 10;
constexpr int kTallPadding = 12;
constexpr int kRound = 12;

QFont cellFont(const TableCell &cell, Qt::Alignment align)
{
    using Look = TableCell::Look;
    auto font = align & Qt::AlignRight ? theme::numberFont(15, cell.look == Look::Strong ? 700 : 500) : theme::font(15, cell.look == Look::Strong ? 600 : 400);
    font.setStrikeOut(cell.look == Look::Struck);
    return font;
}

} // namespace

class Model : public QAbstractTableModel
{
    Q_OBJECT
public:
    using QAbstractTableModel::QAbstractTableModel;

    int rowCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(rows.size()); }
    int columnCount(const QModelIndex &parent = {}) const override { return parent.isValid() ? 0 : int(columns.size()); }
    const TableCell *cell(const QModelIndex &index) const
    {
        const auto &cells = rows[index.row()].cells;
        return index.column() < cells.size() ? &cells[index.column()] : nullptr;
    }
    QVariant data(const QModelIndex &index, int role) const override
    {
        const auto *found = index.isValid() ? cell(index) : nullptr;
        if (role == Qt::DisplayRole && found)
            return found->text;
        if (role == Qt::TextAlignmentRole && index.isValid())
            return QVariant::fromValue(columns[index.column()].align | Qt::AlignVCenter);
        return {};
    }
    QVariant headerData(int section, Qt::Orientation orientation, int role) const override
    {
        if (orientation != Qt::Horizontal || section >= columns.size())
            return {};
        if (role == Qt::DisplayRole)
            return columns[section].title;
        if (role == Qt::TextAlignmentRole)
            return QVariant::fromValue(columns[section].align | Qt::AlignVCenter);
        return {};
    }
    int find(qint64 id) const
    {
        for (int i = 0; i < rows.size(); ++i) {
            if (rows[i].id == id)
                return i;
        }
        return -1;
    }
    void setColumns(const QList<TableColumn> &value)
    {
        beginResetModel();
        columns = value;
        endResetModel();
    }
    void setRows(const QList<TableRow> &value)
    {
        beginResetModel();
        rows = value;
        endResetModel();
    }

    QList<TableColumn> columns;
    QList<TableRow> rows;
};

namespace {

class Delegate : public QStyledItemDelegate
{
public:
    explicit Delegate(DataTable *table) : QStyledItemDelegate(table), m_table(table) {}

    void paint(QPainter *p, const QStyleOptionViewItem &option, const QModelIndex &index) const override
    {
        const auto *model = static_cast<const Model *>(index.model());
        const auto *cell = model->cell(index);
        const bool chosen = option.state & QStyle::State_Selected;
        const bool first = index.column() == 0, last = index.column() == model->columnCount() - 1;
        const auto box = option.rect;
        p->save();
        p->setRenderHint(QPainter::Antialiasing);
        if (chosen || index.row() == m_table->hoveredRow()) {
            QPainterPath path;
            path.addRoundedRect(QRectF(box).adjusted(first ? 0 : -kRound * 2, 0, last ? 0 : kRound * 2, 0), kRound, kRound);
            p->setClipRect(box);
            p->fillPath(path, chosen ? theme::color(Token::Selected) : QColor(0xf3f8f5));
            p->setClipping(false);
        }
        const int current = m_table->currentIndex().row();
        if (index.row() > 0 && !chosen && index.row() - 1 != current)
            p->fillRect(QRect(box.left(), box.top(), box.width(), 1), theme::color(Token::Line));
        if (cell && !cell->text.isEmpty())
            paintCell(*p, box.adjusted(kPadding, 0, -kPadding, 0), *cell, model->columns[index.column()], chosen);
        p->restore();
    }

private:
    static void paintCell(QPainter &p, const QRect &room, const TableCell &cell, const TableColumn &column, bool chosen)
    {
        using Look = TableCell::Look;
        const auto align = column.align;
        if (cell.look == Look::Badge) {
            const auto font = theme::font(14, 600);
            const QFontMetrics metrics(font);
            const int width = qMin(room.width(), metrics.horizontalAdvance(cell.text) + 18);
            const QRect badge(align & Qt::AlignRight ? room.right() - width + 1 : room.left(), room.center().y() - 11, width, 24);
            p.setPen(Qt::NoPen);
            p.setBrush(chosen && cell.back == theme::color(Token::Good) ? theme::color(Token::White) : cell.back);
            p.drawRoundedRect(badge, 8, 8);
            p.setFont(font);
            p.setPen(cell.front.isValid() ? cell.front : theme::color(Token::Ink));
            p.drawText(badge, Qt::AlignCenter | Qt::TextSingleLine, metrics.elidedText(cell.text, Qt::ElideRight, width - 12));
            return;
        }
        const auto font = cellFont(cell, align);
        p.setFont(font);
        p.setPen(theme::color(cell.look == Look::Soft ? Token::Soft : Token::Ink));
        if (column.wraps)
            p.drawText(room, align | Qt::AlignVCenter | Qt::TextWordWrap, cell.text);
        else
            p.drawText(room, align | Qt::AlignVCenter | Qt::TextSingleLine, QFontMetrics(font).elidedText(cell.text, Qt::ElideRight, room.width()));
    }

    DataTable *m_table;
};

} // namespace

DataTable::DataTable(QWidget *parent) : QTableView(parent), m_model(new Model(this))
{
    setModel(m_model);
    setItemDelegate(new Delegate(this));
    setSelectionBehavior(SelectRows);
    setSelectionMode(SingleSelection);
    setEditTriggers(NoEditTriggers);
    setTabKeyNavigation(false);
    setShowGrid(false);
    setWordWrap(false);
    setMouseTracking(true);
    setVerticalScrollMode(ScrollPerPixel);
    verticalScrollBar()->setSingleStep(kRowHeight / 2);
    setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    viewport()->setAutoFillBackground(false);
    verticalHeader()->hide();
    verticalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    verticalHeader()->setDefaultSectionSize(kRowHeight);
    horizontalHeader()->setFixedHeight(kHeaderHeight);
    horizontalHeader()->setSectionResizeMode(QHeaderView::Fixed);
    horizontalHeader()->setHighlightSections(false);
    horizontalHeader()->setSectionsClickable(false);
    connect(selectionModel(), &QItemSelectionModel::currentRowChanged, this, [this](const QModelIndex &current) {
        if (!m_quiet && !m_chooser && current.isValid())
            emit picked(m_model->rows[current.row()].id);
        viewport()->update();
    });
}

void DataTable::setColumns(const QList<TableColumn> &columns)
{
    const auto keep = selected();
    m_quiet = true;
    m_model->setColumns(columns);
    m_quiet = false;
    select(keep);
    fitColumns();
}

void DataTable::setRows(const QList<TableRow> &rows)
{
    const auto keep = selected();
    const int scroll = verticalScrollBar()->value();
    m_hover = -1;
    m_quiet = true;
    m_model->setRows(rows);
    m_quiet = false;
    const int row = keep ? m_model->find(*keep) : -1;
    if (row >= 0) {
        m_quiet = true;
        setCurrentIndex(m_model->index(row, 0));
        m_quiet = false;
    }
    fitRows();
    verticalScrollBar()->setValue(scroll);
}

void DataTable::handle(const std::function<void()> &byQt)
{
    m_afterInput.reset();
    m_handling = true;
    byQt();
    m_handling = false;
    if (m_afterInput)
        select(*m_afterInput);
}

void DataTable::mousePressEvent(QMouseEvent *event)
{
    handle([&] { QTableView::mousePressEvent(event); });
    if (const auto index = indexAt(event->position().toPoint()); m_chooser && index.isValid() && event->button() == Qt::LeftButton)
        emit picked(m_model->rows[index.row()].id);
}

void DataTable::keyPressEvent(QKeyEvent *event)
{
    if (m_chooser && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)) {
        if (const auto id = selected(); id && !event->isAutoRepeat())
            emit picked(*id);
        return;
    }
    handle([&] { QTableView::keyPressEvent(event); });
}

void DataTable::focusInEvent(QFocusEvent *event)
{
    // Qt menandai baris pertama waktu di-Tab, padahal belum dipilih
    const bool none = !currentIndex().isValid();
    m_quiet = true;
    QTableView::focusInEvent(event);
    if (none)
        selectionModel()->clearCurrentIndex();
    m_quiet = false;
}

void DataTable::select(std::optional<qint64> id)
{
    if (m_handling)
        m_afterInput = id;
    const int row = id ? m_model->find(*id) : -1;
    m_quiet = true;
    if (row < 0) {
        clearSelection();
        selectionModel()->clearCurrentIndex();
    } else {
        setCurrentIndex(m_model->index(row, 0));
        scrollTo(currentIndex());
    }
    m_quiet = false;
}

std::optional<qint64> DataTable::selected() const
{
    const auto current = currentIndex();
    if (!current.isValid())
        return {};
    return m_model->rows[current.row()].id;
}

int DataTable::rowCount() const
{
    return m_model->rowCount();
}

qint64 DataTable::idAt(int row) const
{
    return m_model->rows.value(row).id;
}

QString DataTable::textAt(int row, int column) const
{
    return m_model->rows.value(row).cells.value(column).text;
}

void DataTable::fitColumns()
{
    int fixed = 0, flexible = 0;
    for (int i = 0; i < m_model->columns.size(); ++i) {
        const auto &column = m_model->columns[i];
        const bool hidden = viewport()->width() < column.hideBelow;
        setColumnHidden(i, hidden);
        if (hidden)
            continue;
        fixed += column.width;
        flexible += column.width == 0;
    }
    const int rest = qMax(80, (viewport()->width() - fixed) / qMax(1, flexible));
    for (int i = 0; i < m_model->columns.size(); ++i)
        setColumnWidth(i, m_model->columns[i].width ? m_model->columns[i].width : rest);
    fitRows();
}

void DataTable::fitRows()
{
    for (const int row : std::exchange(m_tall, {}))
        setRowHeight(row, kRowHeight);
    for (int i = 0; i < m_model->columns.size(); ++i) {
        const auto &column = m_model->columns[i];
        const int room = columnWidth(i) - 2 * kPadding;
        for (int row = 0; column.wraps && room > 0 && row < m_model->rows.size(); ++row) {
            const auto &cell = m_model->rows[row].cells.value(i);
            const QFontMetrics metrics(cellFont(cell, column.align));
            if (metrics.horizontalAdvance(cell.text) <= room)
                continue;
            setRowHeight(row, qMax(kRowHeight, metrics.boundingRect(QRect(0, 0, room, 10'000), Qt::TextWordWrap, cell.text).height() + 2 * kTallPadding));
            m_tall << row;
        }
    }
}

void DataTable::resizeEvent(QResizeEvent *event)
{
    QTableView::resizeEvent(event);
    fitColumns();
}

void DataTable::setHover(int row)
{
    if (row == m_hover)
        return;
    m_hover = row;
    viewport()->update();
}

void DataTable::mouseMoveEvent(QMouseEvent *event)
{
    setHover(rowAt(event->position().toPoint().y()));
    if (!event->buttons())
        QTableView::mouseMoveEvent(event);
}

void DataTable::leaveEvent(QEvent *event)
{
    setHover(-1);
    QTableView::leaveEvent(event);
}

namespace {

class Steering : public QObject
{
public:
    Steering(QLineEdit *edit, DataTable *table) : QObject(edit), m_table(table) { edit->installEventFilter(this); }

protected:
    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::KeyPress) {
            const int key = static_cast<QKeyEvent *>(event)->key();
            if (key == Qt::Key_Down || key == Qt::Key_Up || key == Qt::Key_PageDown || key == Qt::Key_PageUp) {
                QCoreApplication::sendEvent(m_table, event);
                return true;
            }
        }
        return QObject::eventFilter(object, event);
    }

private:
    DataTable *m_table;
};

} // namespace

void steerWithArrows(QLineEdit *edit, DataTable *table)
{
    new Steering(edit, table);
}

void Choice::remember(const QString &text, std::optional<qint64> id)
{
    m_text = text;
    m_id = id;
}

bool Choice::restore(DataTable *table, const QString &text)
{
    if (!text.startsWith(m_text)) // diketik ulang, bukan angka dari scanner
        m_id.reset();
    if (!m_id || m_text != text)
        return false;
    table->select(m_id);
    return table->selected() == m_id;
}

TablePanel::TablePanel(QWidget *parent)
    : QFrame(parent), m_stack(new QStackedWidget(this)), m_table(new DataTable), m_empty(new EmptyState)
{
    setProperty("panel", "white");
    m_stack->addWidget(m_table);
    m_stack->addWidget(m_empty);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(10, 4, 10, 8);
    layout->addWidget(m_stack);
}

void TablePanel::setRows(const QList<TableRow> &rows, const QString &emptyTitle, const QString &emptyText, const QString &emptyAction)
{
    m_table->setRows(rows);
    if (rows.isEmpty())
        m_empty->setContent(emptyTitle, emptyText, emptyAction);
    m_stack->setCurrentWidget(rows.isEmpty() ? static_cast<QWidget *>(m_empty) : m_table);
}

} // namespace ks

#include "table.moc"
