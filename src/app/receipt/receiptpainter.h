#pragma once

#include "core/sales.h"

#include <QImage>
#include <QRectF>

class QPainter;

namespace ks {

// Menyusun dan menggambar struk. Pratinjau, printer, dan PDF memakai penggambar yang sama, jadi hasilnya sama.
// Semua teks sudah disusun di konstruktor, sehingga paint() boleh dipanggil dari utas lain.
class ReceiptPainter
{
public:
    ReceiptPainter(const Receipt &receipt, int paperMm);

    static int printableMm(int paperMm) { return paperMm >= 80 ? 72 : 48; }

    QString title() const { return m_title; } // "Struk 0047", untuk nama pekerjaan cetak dan PDF
    int paperMm() const { return m_paperMm; }
    QStringList lines() const; // semua tulisannya, menurut urutan di kertas
    QSizeF sizeMm() const { return {qreal(m_paperMm), m_height}; } // selebar kertasnya, setinggi isinya

    // Menggambar mulai dari pojok kiri atas kertas. Kalau penghalusan huruf dimatikan di painter, hasilnya
    // hanya hitam dan putih.
    void paint(QPainter &painter, qreal dotsPerMm) const;

private:
    struct Style
    {
        int size; // 40 per milimeter
        int weight;
    };
    struct Text
    {
        QRectF box;
        QString text;
        Style style;
        Qt::Alignment align;
        bool white = false;
    };

    static constexpr Style kNormal{119, 600};
    static constexpr Style kShop{162, 800};
    static constexpr Style kTotal{170, 800};

    static qreal lineHeight(const Style &style);
    static qreal widthOf(const QString &text, const Style &style);
    static QStringList wrap(const QString &text, const Style &style, qreal width);
    static Style shrinkToFit(const QString &text, Style style, qreal width);

    void addLine(const QRectF &box, const QString &text, const Style &style, Qt::Alignment align, bool white = false);
    void centered(const QString &text, const Style &style);
    void pair(const QString &left, const QString &right, const Style &style = kNormal);
    void rule();
    void voidStamp(const QString &text);
    void logo(const QByteArray &image);
    void items(const QList<ReceiptLine> &lines);
    void returned(const Receipt &receipt);

    int m_paperMm;
    qreal m_left;  // tepi kiri area cetak
    qreal m_width; // lebar area cetak
    qreal m_height = 0;
    QString m_title;
    QList<Text> m_texts;
    QList<qreal> m_rules;
    QList<QRectF> m_blocks;
    QImage m_logo;
    QRectF m_logoBox;
};

// Satu halaman PDF sebesar struknya.
Result<void> saveReceiptPdf(const Receipt &receipt, int paperMm, const QString &path);

} // namespace ks
