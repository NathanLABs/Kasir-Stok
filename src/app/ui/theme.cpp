#include "app/ui/theme.h"

#include "app/ui/focusring.h"
#include "app/ui/secondclick.h"

#include <QApplication>
#include <QDirIterator>
#include <QFontDatabase>
#include <QPainter>
#include <QStyleFactory>
#include <QSvgRenderer>

using namespace Qt::StringLiterals;

namespace ks::theme {

namespace {

constexpr auto kFamily = "Plus Jakarta Sans"_L1;

QString css(Token token)
{
    return color(token).name();
}

QString styleSheet()
{
    QString sheet = uR"(
        QWidget { color: @ink; }
        QToolTip { background: @ink; color: @white; border: 0; padding: 6px 10px; }

        QLineEdit, QComboBox, QPlainTextEdit {
            background: @white; border: 2px solid @border; border-radius: 12px;
            padding: 0 11px; min-height: 38px; font-weight: 600;
            selection-background-color: @green; selection-color: @white;
            placeholder-text-color: @placeholder;
        }
        QLineEdit:focus, QComboBox:focus, QPlainTextEdit:focus { border-color: @green; }
        QLineEdit:disabled, QComboBox:disabled { background: @disabledBack; color: @disabledText; }
        QLineEdit[error="true"] { border-color: @red; }
        QLineEdit[bare="true"] { background: transparent; border: 0; padding: 0; min-height: 0; font-weight: 400; }
        QLineEdit[size="small"] { min-height: 32px; padding: 0 7px; }
        QLineEdit[size="large"] { min-height: 46px; font-size: 19px; font-weight: 700; }

        QComboBox::drop-down { border: 0; width: 30px; }
        QComboBox::down-arrow { image: url(:/ui/arrow.svg); width: 13px; height: 13px; }
        QComboBox QAbstractItemView {
            background: @white; border: 1px solid @border; border-radius: 0; outline: 0; padding: 4px;
            selection-background-color: @selected; selection-color: @ink;
        }
        QComboBox QAbstractItemView::item { min-height: 36px; padding: 0 8px; }

        QCheckBox { spacing: 10px; font-weight: 600; }
        QCheckBox::indicator { width: 22px; height: 22px; border: 2px solid @border; border-radius: 7px; background: @white; }
        QCheckBox::indicator:checked { background: @green; border-color: @green; image: url(:/ui/check.svg); }
        QCheckBox::indicator:focus { border-color: @focus; }

        QScrollArea, QAbstractScrollArea { background: transparent; border: 0; }
        QScrollBar:vertical { background: transparent; width: 10px; margin: 2px; }
        QScrollBar::handle:vertical { background: #a9bfb3; border-radius: 3px; min-height: 36px; }
        QScrollBar::handle:vertical:hover { background: @border; }
        QScrollBar::add-line, QScrollBar::sub-line, QScrollBar::add-page, QScrollBar::sub-page { background: none; height: 0; }

        QLabel[role="title"] { font-size: 21px; font-weight: 800; }
        QLabel[role="heading"] { font-size: 16px; font-weight: 700; }
        QLabel[role="caption"] { font-size: 14px; font-weight: 600; }
        QLabel[role="soft"] { color: @soft; }
        QLabel[role="note"] { color: @soft; font-size: 14px; }
        QLabel[role="strong"] { font-weight: 700; }
        QLabel[role="error"] { color: @red; font-size: 14px; font-weight: 600; }

        QTableView { background: transparent; border: 0; outline: 0; selection-background-color: transparent; }
        QHeaderView { background: transparent; border: 0; }
        QHeaderView::section { background: @white; color: @soft; border: 0; padding: 0 10px; font-size: 14px; font-weight: 600; }

        QCalendarWidget QWidget#qt_calendar_navigationbar { background: @white; min-height: 44px; }
        QCalendarWidget QToolButton {
            background: transparent; border: 0; border-radius: 10px; padding: 0 10px; margin: 2px;
            min-height: 36px; font-size: 16px; font-weight: 700; color: @ink;
        }
        QCalendarWidget QToolButton:hover { background: @background; }
        QCalendarWidget QToolButton::menu-indicator { image: none; }
        QCalendarWidget QToolButton#qt_calendar_prevmonth { qproperty-icon: url(:/ui/left.svg); }
        QCalendarWidget QToolButton#qt_calendar_nextmonth { qproperty-icon: url(:/ui/right.svg); }
        QCalendarWidget QAbstractItemView {
            background: @white; outline: 0; font-size: 15px;
            selection-background-color: @green; selection-color: @white;
        }
        QCalendarWidget QAbstractItemView:disabled { color: @placeholder; }

        QFrame[panel="white"] { background: @white; border-radius: 20px; }
        QFrame[panel="quiet"] { background: @background; border-radius: 16px; }
        QFrame[panel="good"] { background: @good; border-radius: 18px; }
        QFrame[panel="warn"] { background: @warn; border-radius: 18px; }
        QFrame[panel="sheet"] { background: @white; border-top-left-radius: 28px; border-bottom-left-radius: 28px; }
        QFrame[panel="tint"] { background: @tint; border-top-left-radius: 28px; border-bottom-left-radius: 28px; }
    )"_s;
    const std::pair<QLatin1StringView, Token> names[] = {
        {"@background"_L1, Token::Background},
        {"@placeholder"_L1, Token::Placeholder},
        {"@disabledBack"_L1, Token::DisabledBack},
        {"@disabledText"_L1, Token::DisabledText},
        {"@selected"_L1, Token::Selected},
        {"@border"_L1, Token::Border},
        {"@green"_L1, Token::Green},
        {"@white"_L1, Token::White},
        {"@focus"_L1, Token::Focus},
        {"@soft"_L1, Token::Soft},
        {"@good"_L1, Token::Good},
        {"@warn"_L1, Token::Warn},
        {"@tint"_L1, Token::Tint},
        {"@ink"_L1, Token::Ink},
        {"@red"_L1, Token::Red},
    };
    for (const auto &[name, token] : names)
        sheet.replace(name, css(token));
    return sheet;
}

QLatin1StringView iconPath(Icon icon)
{
    switch (icon) {
    case Icon::Cart:
        return R"(<path d="M3 4h2l2.4 11h10.2L20 8H6.2"/><circle cx="9" cy="19.5" r="1.4"/><circle cx="16.5" cy="19.5" r="1.4"/>)"_L1;
    case Icon::Receipt:
        return R"(<path d="M6 3h12v18l-3-2-3 2-3-2-3 2zM9.5 8h5M9.5 12h5"/>)"_L1;
    case Icon::Notebook:
        return R"(<path d="M5 4h14v16H5zM9 4v16M12.5 9H16M12.5 13H16"/>)"_L1;
    case Icon::Chart:
        return R"(<path d="M5 20v-7M12 20V5M19 20v-10"/>)"_L1;
    case Icon::Drawer:
        return R"(<path d="M4 10h16v9H4zM7 10V5h10v5M10 14.5h4"/>)"_L1;
    case Icon::Box:
        return R"(<path d="M4 8l8-4 8 4v8l-8 4-8-4zM4 8l8 4 8-4M12 12v8"/>)"_L1;
    case Icon::Shelf:
        return R"(<path d="M4 20V4M20 4v16M4 9h16M4 15h16M4 20h16M8 9V6M12 9V6M14 15v-3"/>)"_L1;
    case Icon::Sliders:
        return R"(<path d="M4 7h9M17 7h3M4 17h3M11 17h9"/><circle cx="15" cy="7" r="2"/><circle cx="9" cy="17" r="2"/>)"_L1;
    case Icon::Scan:
        return R"(<path d="M4 7V5h3M17 5h3v2M20 17v2h-3M7 19H4v-2M8 9v6M12 9v6M16 9v6"/>)"_L1;
    case Icon::Search:
        return R"(<circle cx="11" cy="11" r="6.5"/><path d="M16 16l4 4"/>)"_L1;
    case Icon::Lock:
        return R"(<path d="M6 11h12v9H6zM8.5 11V8a3.5 3.5 0 0 1 7 0v3"/>)"_L1;
    case Icon::Close:
        return R"(<path d="M7 7l10 10M17 7L7 17"/>)"_L1;
    }
    return {};
}

} // namespace

QColor color(Token token)
{
    switch (token) {
    case Token::Green: return QColor(0x1e6148);
    case Token::GreenDark: return QColor(0x174c39);
    case Token::Ink: return QColor(0x15332a);
    case Token::Soft: return QColor(0x466056);
    case Token::Background: return QColor(0xe7efea);
    case Token::Hover: return QColor(0xd6e6dd);
    case Token::White: return QColor(0xffffff);
    case Token::Line: return QColor(0xdae5de);
    case Token::Border: return QColor(0x6f8a7d);
    case Token::Placeholder: return QColor(0x566f65);
    case Token::Halo: return QColor(0xa9d3bd);
    case Token::Focus: return QColor(0xb84d00);
    case Token::Selected: return QColor(0xdcefe3);
    case Token::Red: return QColor(0x96281a);
    case Token::RedDark: return QColor(0x7a1f14);
    case Token::Low: return QColor(0x8f4a00);
    case Token::Good: return QColor(0xd5ecd9);
    case Token::GoodText: return QColor(0x14472f);
    case Token::Warn: return QColor(0xffe0ad);
    case Token::Tint: return QColor(0xcadcd1);
    case Token::DisabledBack: return QColor(0xeef3f0);
    case Token::DisabledText: return QColor(0x5d736a);
    case Token::GoDisabledBack: return QColor(0xc6d3cc);
    case Token::GoDisabledText: return QColor(0x3f564c);
    case Token::PayCash: return QColor(0x23875c);
    case Token::PayQris: return QColor(0x4295da);
    case Token::PayTransfer: return QColor(0x6846b8);
    case Token::PayDebt: return QColor(0xdd7426);
    }
    return {};
}

QColor categoryColor(int index)
{
    static constexpr QRgb colors[] = {0xfae3a0, 0xbcdff2, 0xfbcfc0, 0xcbe6bd, 0xddd2ee, 0xf7cfe0, 0xc5e8e2, 0xe5dcc3};
    return QColor(colors[qBound(0, index, 7)]);
}

QList<Pair> pairs()
{
    const auto c = [](Token t) { return color(t); };
    const QColor railSpeck(66, 122, 101);
    return {
        {c(Token::Ink), c(Token::White), 4.5, u"tulisan di lembar putih"_s},
        {c(Token::Ink), c(Token::Background), 4.5, u"tulisan di area kerja"_s},
        {c(Token::Ink), c(Token::Hover), 4.5, u"tombol disorot"_s},
        {c(Token::Ink), c(Token::Selected), 4.5, u"baris terpilih"_s},
        {c(Token::Ink), c(Token::Good), 4.5, u"kembalian"_s},
        {c(Token::Ink), c(Token::Warn), 4.5, u"uang kurang"_s},
        {c(Token::Ink), c(Token::Tint), 4.5, u"lembar struk"_s},
        {c(Token::Soft), c(Token::White), 4.5, u"tulisan sekunder di lembar putih"_s},
        {c(Token::Soft), c(Token::Background), 4.5, u"tulisan sekunder di area kerja"_s},
        {c(Token::Soft), c(Token::Selected), 4.5, u"tulisan sekunder di baris terpilih"_s},
        {c(Token::Placeholder), c(Token::White), 4.5, u"contoh isian"_s},
        {c(Token::White), c(Token::Green), 4.5, u"tombol utama"_s},
        {c(Token::White), c(Token::GreenDark), 4.5, u"tombol utama disorot"_s},
        {c(Token::White), railSpeck, 4.5, u"menu di atas bintik enamel"_s},
        {c(Token::White), c(Token::Ink), 4.5, u"pilihan aktif dan pesan"_s},
        {c(Token::White), c(Token::Red), 4.5, u"tombol pembatalan"_s},
        {c(Token::White), c(Token::RedDark), 4.5, u"tombol pembatalan disorot"_s},
        {c(Token::Red), c(Token::White), 4.5, u"kesalahan di lembar putih"_s},
        {c(Token::Red), c(Token::Background), 4.5, u"tombol merah biasa"_s},
        {c(Token::White), c(Token::Low), 4.5, u"lencana menipis"_s},
        {c(Token::GoodText), c(Token::Good), 4.5, u"lencana lunas"_s},
        {c(Token::GoDisabledText), c(Token::GoDisabledBack), 4.5, u"tombol besar mati"_s},
        {c(Token::DisabledText), c(Token::DisabledBack), 4.5, u"tombol mati"_s},
        {c(Token::PayCash), c(Token::White), 3.0, u"grafik dan tunai"_s},
        {c(Token::PayQris), c(Token::White), 3.0, u"QRIS"_s},
        {c(Token::PayTransfer), c(Token::White), 3.0, u"transfer"_s},
        {c(Token::PayDebt), c(Token::White), 3.0, u"kasbon"_s},
        {c(Token::Border), c(Token::White), 3.0, u"garis isian"_s},
        {c(Token::Border), c(Token::Background), 3.0, u"garis isian di area kerja"_s},
        {c(Token::Focus), c(Token::White), 3.0, u"tanda fokus di lembar putih"_s},
        {c(Token::Focus), c(Token::Background), 3.0, u"tanda fokus di area kerja"_s},
        {c(Token::White), c(Token::Green), 3.0, u"tanda fokus di menu"_s},
    };
}

QFont font(int pixels, int weight)
{
    QFont f(kFamily);
    f.setPixelSize(pixels);
    f.setWeight(QFont::Weight(weight));
    f.setWordSpacing(pixels * 0.09);
    return f;
}

QFont numberFont(int pixels, int weight)
{
    QFont f = font(pixels, weight);
    f.setFeature(QFont::Tag("tnum"), 1);
    return f;
}

QPixmap blirik(qreal ratio)
{
    constexpr int kSide = 150;
    QPixmap tile(QSize(kSide, kSide) * ratio);
    tile.setDevicePixelRatio(ratio);
    tile.fill(color(Token::Green));
    QPainter p(&tile);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    p.setBrush(QColor(255, 255, 255, 38));
    qint64 seed = 7;
    const auto random = [&] {
        seed = seed * 16807 % 2147483647;
        return qreal(seed) / 2147483647;
    };
    for (int i = 0; i < 150; ++i) {
        const qreal x = random() * kSide, y = random() * kSide;
        const qreal u1 = random(), u2 = random(), v1 = random(), v2 = random();
        const qreal a = 0.5 + u1 * u2 * 3, b = 0.45 + v1 * v2 * 2.2, turn = random() * 180;
        for (const int dx : {-kSide, 0, kSide}) {
            for (const int dy : {-kSide, 0, kSide}) {
                p.save();
                p.translate(x + dx, y + dy);
                p.rotate(turn);
                p.drawEllipse(QPointF(0, 0), a, b);
                p.restore();
            }
        }
    }
    return tile;
}

QPixmap icon(Icon icon, const QColor &color, int size, qreal ratio)
{
    const QString svg = uR"(<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke="%1" )"
                        uR"(stroke-width="2" stroke-linecap="round" stroke-linejoin="round">%2</svg>)"_s.arg(color.name(), iconPath(icon));
    QPixmap pixmap(QSize(size, size) * ratio);
    pixmap.setDevicePixelRatio(ratio);
    pixmap.fill(Qt::transparent);
    QPainter p(&pixmap);
    QSvgRenderer(svg.toUtf8()).render(&p, QRectF(0, 0, size, size));
    return pixmap;
}

void apply(QApplication &app)
{
    QDirIterator fonts(u":/fonts"_s, {u"*.ttf"_s});
    while (fonts.hasNext())
        QFontDatabase::addApplicationFont(fonts.next());
    app.setStyle(QStyleFactory::create(u"Fusion"_s));
    app.setFont(font(15));

    QPalette palette = app.palette();
    palette.setColor(QPalette::Window, color(Token::Background));
    palette.setColor(QPalette::Base, color(Token::White));
    for (const auto role : {QPalette::WindowText, QPalette::Text, QPalette::ButtonText})
        palette.setColor(role, color(Token::Ink));
    palette.setColor(QPalette::PlaceholderText, color(Token::Placeholder));
    palette.setColor(QPalette::Highlight, color(Token::Green));
    palette.setColor(QPalette::HighlightedText, color(Token::White));
    app.setPalette(palette);
    app.setStyleSheet(styleSheet());
    new FocusRing(&app);
    watchClicks();
}

} // namespace ks::theme
