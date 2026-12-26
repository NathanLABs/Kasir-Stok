#pragma once

#include <QColor>
#include <QFrame>
#include <QTableView>

#include <functional>
#include <optional>

class QLineEdit;
class QStackedWidget;

namespace ks {

class EmptyState;

struct TableCell
{
    enum class Look { Plain, Strong, Soft, Struck, Badge };
    QString text;
    Look look = Look::Plain;
    QColor back = {};
    QColor front = {};
};

struct TableRow
{
    qint64 id = 0;
    QList<TableCell> cells;
};

struct TableColumn
{
    QString title;
    int width = 0;
    Qt::Alignment align = Qt::AlignLeft;
    int hideBelow = 0;
    bool wraps = false;
};

class DataTable : public QTableView
{
    Q_OBJECT
public:
    explicit DataTable(QWidget *parent = nullptr);

    void setColumns(const QList<TableColumn> &columns);
    void setRows(const QList<TableRow> &rows);
    void select(std::optional<qint64> id);
    std::optional<qint64> selected() const;
    void setChooser(bool chooser) { m_chooser = chooser; }

    int rowCount() const;
    qint64 idAt(int row) const;
    QString textAt(int row, int column) const;
    int hoveredRow() const { return m_hover; }

    // angka pertama dari scanner jangan melompat ke baris lain
    void keyboardSearch(const QString &) override {}

signals:
    void picked(qint64 id);

protected:
    void resizeEvent(QResizeEvent *event) override;
    void focusInEvent(QFocusEvent *event) override;
    void keyPressEvent(QKeyEvent *event) override;
    void mousePressEvent(QMouseEvent *event) override;
    void mouseMoveEvent(QMouseEvent *event) override;
    void leaveEvent(QEvent *event) override;

private:
    void handle(const std::function<void()> &byQt);
    void fitColumns();
    void fitRows();
    void setHover(int row);

    class Model *m_model;
    int m_hover = -1;
    QList<int> m_tall;
    bool m_quiet = false;
    bool m_chooser = false;
    bool m_handling = false;
    std::optional<std::optional<qint64>> m_afterInput;
};

void steerWithArrows(QLineEdit *edit, DataTable *table);

// kolom cari bisa kemasukan angka pertama dari scanner sebentar. begitu tulisannya kembali, pilihannya juga
class Choice
{
public:
    void remember(const QString &text, std::optional<qint64> id);
    bool restore(DataTable *table, const QString &text);

private:
    QString m_text;
    std::optional<qint64> m_id;
};

class TablePanel : public QFrame
{
    Q_OBJECT
public:
    explicit TablePanel(QWidget *parent = nullptr);

    DataTable *table() const { return m_table; }
    EmptyState *empty() const { return m_empty; }
    void setRows(const QList<TableRow> &rows, const QString &emptyTitle, const QString &emptyText, const QString &emptyAction = {});

private:
    QStackedWidget *m_stack;
    DataTable *m_table;
    EmptyState *m_empty;
};

} // namespace ks
