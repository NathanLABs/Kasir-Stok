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
    QColor back = {}; // lencana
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
    int width = 0; // 0: mengisi sisanya
    Qt::Alignment align = Qt::AlignLeft;
    int hideBelow = 0; // disembunyikan kalau tabelnya lebih sempit dari ini
};

// Daftar dengan satu baris terpilih. Baris dikenali dari nomornya, jadi pilihannya tetap walau isinya diperbarui.
class DataTable : public QTableView
{
    Q_OBJECT
public:
    explicit DataTable(QWidget *parent = nullptr);

    void setColumns(const QList<TableColumn> &columns);
    void setRows(const QList<TableRow> &rows);
    void select(std::optional<qint64> id); // tanpa sinyal; tidak ada yang terpilih kalau nomornya tidak ada
    std::optional<qint64> selected() const;
    // Daftar untuk memilih satu kali: tombol panah hanya menyorot, yang memilih adalah klik atau Enter.
    void setChooser(bool chooser) { m_chooser = chooser; }

    int rowCount() const;
    qint64 idAt(int row) const;
    QString textAt(int row, int column) const;
    int hoveredRow() const { return m_hover; }

signals:
    void picked(qint64 id); // dipilih pengguna dengan mouse atau keyboard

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
    void setHover(int row);

    class Model *m_model;
    int m_hover = -1;
    bool m_quiet = false;
    bool m_chooser = false;
    bool m_handling = false;                           // Qt belum selesai menangani klik atau tombol ini
    std::optional<std::optional<qint64>> m_afterInput; // pilihan yang diminta selama itu
};

// Panah atas dan bawah di isian ini menggeser pilihan di tabelnya, tanpa meninggalkan isiannya.
void steerWithArrows(QLineEdit *edit, DataTable *table);

// Tabel di atas lembar putih, atau penjelasan kalau tidak ada isinya.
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
