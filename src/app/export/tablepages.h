#pragma once

#include "core/sheet.h"

#include <QSize>

class QPainter;

namespace ks {

// susunan halaman PDF, 1 satuan = 1/10 titik
class TablePages
{
public:
    TablePages(const QString &title, const QList<SheetTable> &tables, const QString &language);

    int count() const { return int(m_pages.size()); }
    QSize size() const { return m_size; }
    void paint(QPainter &painter, int page) const;

private:
    struct Column
    {
        int left = 0;
        int width = 0;
        int least = 0;
        int natural = 0;
        bool right = false;
        bool solid = false; // angka, tanggal, atau jam
    };
    struct Grid
    {
        QList<Column> columns;
        QList<int> heights;
        int headHeight = 0;
        int font = 0;
    };
    struct Part
    {
        qsizetype table = 0;
        qsizetype first = 0;
        qsizetype last = 0;
        int top = 0;
        bool heading = false;
    };

    Grid measure(const SheetTable &table) const;
    int roomFor(const Grid &grid) const;
    void setWidths(Grid &grid) const;
    void arrange();
    int rowHeight(const Grid &grid, const QStringList &texts, int weight) const;
    QStringList textsOf(const QList<Cell> &row) const;
    int paintRow(QPainter &painter, const Grid &grid, const QStringList &texts, int weight, int top, int height) const;

    const QString m_title;
    const QList<SheetTable> m_tables;
    const QString m_language;
    QSize m_size;
    QList<Grid> m_grids;
    QList<QList<Part>> m_pages;
};

QByteArray toPdf(const QString &title, const QList<SheetTable> &tables, const QString &language);

} // namespace ks
