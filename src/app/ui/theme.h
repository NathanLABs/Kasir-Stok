#pragma once

#include <QColor>
#include <QFont>
#include <QList>
#include <QPixmap>
#include <QString>

class QApplication;

namespace ks::theme {

enum class Token {
    Green,
    GreenDark,
    Ink,
    Soft,
    Background,
    Hover,
    White,
    Line,
    Border,
    Placeholder,
    Halo,
    Focus,
    Selected,
    Red,
    RedDark,
    Low,
    Good,
    GoodText,
    Warn,
    Tint,
    DisabledBack,
    DisabledText,
    GoDisabledBack,
    GoDisabledText,
    PayCash,
    PayQris,
    PayTransfer,
    PayDebt,
};

QColor color(Token token);
QColor categoryColor(int index); // 0 sampai 7

struct Pair
{
    QColor front;
    QColor back;
    qreal minimum;
    QString where;
};
QList<Pair> pairs();

QFont font(int pixels, int weight = QFont::Normal);
QFont numberFont(int pixels, int weight = QFont::Normal);
QPixmap blirik(qreal ratio);

enum class Icon { Cart, Receipt, Notebook, Box, Shelf, Chart, Sliders, Drawer, Scan, Search, Lock, Close };
QPixmap icon(Icon icon, const QColor &color, int size, qreal ratio);

void apply(QApplication &app);

} // namespace ks::theme
