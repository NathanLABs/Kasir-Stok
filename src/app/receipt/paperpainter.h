#pragma once

#include <QImage>
#include <QRectF>
#include <QStringList>

class QPainter;

namespace ks {

// dipakai bareng pratinjau, printer, dan PDF
class PaperPainter
{
public:
    static int printableMm(int paperMm) { return paperMm >= 80 ? 72 : 48; }

    QString title() const { return m_title; }
    int paperMm() const { return m_paperMm; }
    QStringList lines() const;
    QSizeF sizeMm() const { return {qreal(m_paperMm), m_height}; }

    void paint(QPainter &painter, qreal dotsPerMm) const;

protected:
    struct Style
    {
        int size;
        int weight;
    };

    static constexpr Style kNormal{119, 600};
    static constexpr Style kShop{162, 800};
    static constexpr Style kTotal{170, 800};
    static constexpr qreal kColumnGap = 1.6;

    PaperPainter(const QString &title, int paperMm);

    static qreal lineHeight(const Style &style);
    static qreal widthOf(const QString &text, const Style &style);
    static QStringList wrap(const QString &text, const Style &style, qreal width);

    void addLine(const QRectF &box, const QString &text, const Style &style, Qt::Alignment align, bool white = false);
    void centered(const QString &text, const Style &style);
    void pair(const QString &left, const QString &right, const Style &style = kNormal);
    void rule();
    void stamp(const QString &text);
    void logo(const QByteArray &image);
    void finish();

    int m_paperMm;
    qreal m_left;
    qreal m_width;
    qreal m_height;

private:
    struct Text
    {
        QRectF box;
        QString text;
        Style style;
        Qt::Alignment align;
        bool white = false;
    };

    static Style shrinkToFit(const QString &text, Style style, qreal width);

    QString m_title;
    QList<Text> m_texts;
    QList<qreal> m_rules;
    QList<QRectF> m_blocks;
    QImage m_logo;
    QRectF m_logoBox;
};

} // namespace ks
