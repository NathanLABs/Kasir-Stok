#pragma once

#include <QColor>
#include <QFont>
#include <QList>
#include <QPixmap>
#include <QString>

class QApplication;

// Warna, huruf, dan gambar dari mockup "Rak barang".
namespace ks::theme {

enum class Token {
    Green,       // warna utama
    GreenDark,   // tombol utama saat disorot
    Ink,         // tulisan
    Soft,        // tulisan sekunder
    Background,  // area kerja dan tombol biasa
    Hover,       // tombol biasa saat disorot
    White,
    Line,        // garis antarbaris
    Border,      // garis kotak isian
    Placeholder, // contoh isian
    Halo,        // lingkar kotak isian yang aktif
    Focus,       // tanda fokus keyboard
    Selected,    // baris terpilih
    Red,
    RedDark,
    Low,         // lencana stok menipis
    Good,        // kembalian, lunas
    GoodText,
    Warn,        // uang kurang, struk gagal
    Tint,        // lembar struk
    DisabledBack,
    DisabledText,
    GoDisabledBack,
    GoDisabledText,
};

QColor color(Token token);
QColor categoryColor(int index); // 0 sampai 7

// Pasangan warna yang benar-benar dipakai, untuk diperiksa kontrasnya.
struct Pair
{
    QColor front;
    QColor back;
    qreal minimum;
    QString where;
};
QList<Pair> pairs();

QFont font(int pixels, int weight = QFont::Normal);
QFont numberFont(int pixels, int weight = QFont::Normal); // semua angka sama lebar, untuk kolom
QPixmap blirik(qreal ratio);                              // pola enamel 150x150 untuk menu kiri

enum class Icon { Cart, Receipt, Notebook, Box, Shelf, Chart, Sliders, Drawer, Scan, Search, Lock, Close };
QPixmap icon(Icon icon, const QColor &color, int size, qreal ratio);

void apply(QApplication &app);

} // namespace ks::theme
