#include "app/ui/controls.h"

#include "app/ui/theme.h"

#include <QApplication>
#include <QDir>
#include <QHBoxLayout>
#include <QKeyEvent>
#include <QPainter>
#include <QRegularExpressionValidator>
#include <QPointer>
#include <QScrollArea>
#include <QStyle>
#include <QTimer>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

namespace {

struct Look
{
    int height;
    int radius;
    int padding;
    int pixels;
    int weight;
};

Look lookOf(Button::Kind kind)
{
    switch (kind) {
    case Button::Kind::Go: return {62, 18, 20, 19, 700};
    case Button::Kind::Chip: return {42, 21, 16, 15, 600};
    case Button::Kind::SmallChip: return {38, 19, 13, 15, 600};
    case Button::Kind::Segment: return {44, 12, 10, 15, 600};
    case Button::Kind::QuietSegment: return {36, 9, 13, 14, 600};
    case Button::Kind::Quick: return {46, 13, 10, 15, 700};
    case Button::Kind::Step: return {40, 11, 12, 20, 600};
    case Button::Kind::Number: return {40, 11, 4, 15, 700};
    case Button::Kind::Link: return {38, 10, 0, 15, 700};
    case Button::Kind::Nav: return {46, 12, 14, 15, 600};
    default: return {42, 12, 14, 15, 600};
    }
}

QFont capFont()
{
    return theme::font(13, 600);
}

QSize capSize(const QString &key)
{
    return {QFontMetrics(capFont()).horizontalAdvance(key) + 14, 20};
}

void paintCap(QPainter &p, const QRect &rect, const QString &key)
{
    p.save();
    p.setPen(Qt::NoPen);
    p.setBrush(theme::color(Token::Hover));
    p.drawRoundedRect(rect, 7, 7);
    p.setPen(theme::color(Token::Ink));
    p.setFont(capFont());
    p.drawText(rect, Qt::AlignCenter, key);
    p.restore();
}

} // namespace

Button::Button(const QString &label, QWidget *parent, Kind kind) : QPushButton(parent), m_kind(kind)
{
    setAutoDefault(false);
    setFocusPolicy(Qt::TabFocus); // setelah diklik, keyboard tetap di isiannya: Enter berikutnya tidak menekan tombol ini lagi
    setCursor(Qt::PointingHandCursor);
    setSizePolicy(QSizePolicy::Minimum, QSizePolicy::Fixed);
    if (kind == Kind::Chip || kind == Kind::SmallChip || kind == Kind::Segment || kind == Kind::QuietSegment || kind == Kind::Nav)
        setCheckable(true);
    setLabel(label);
}

void Button::setLabel(const QString &label)
{
    m_label = label;
    QString escaped = label;
    setText(escaped.replace(u'&', u"&&"_s)); // supaya tidak menjadi pintasan Alt
    setAccessibleName(label);
    updateGeometry();
    update();
}

void Button::setKeyHint(const QString &hint)
{
    m_keyHint = hint;
    updateGeometry();
    update();
}

void Button::setKind(Kind kind)
{
    m_kind = kind;
    updateGeometry();
    update();
}

void Button::setChipColor(const QColor &color)
{
    m_chip = color;
    update();
}

void Button::setLocked(bool locked)
{
    m_locked = locked;
    updateGeometry();
    update();
}

QSize Button::sizeHint() const
{
    const auto look = lookOf(m_kind);
    int width = QFontMetrics(theme::font(look.pixels, look.weight)).horizontalAdvance(m_label) + 2 * look.padding + 2;
    if (!m_keyHint.isEmpty())
        width += (m_kind == Kind::Go ? 12 : 8) + capSize(m_keyHint).width();
    if (m_locked)
        width += 24;
    return {width, look.height};
}

int Button::textRoom() const
{
    const int cap = m_keyHint.isEmpty() ? 0 : (m_kind == Kind::Go ? 12 : 8) + capSize(m_keyHint).width();
    return qMax(0, width() - 2 * qMin(lookOf(m_kind).padding, 8) - cap - (m_locked ? 24 : 0));
}

bool Button::isElided() const
{
    const auto look = lookOf(m_kind);
    return QFontMetrics(theme::font(look.pixels, look.weight)).horizontalAdvance(m_label) > textRoom();
}

void Button::paintEvent(QPaintEvent *)
{
    const auto look = lookOf(m_kind);
    const bool hot = isEnabled() && (underMouse() || isDown());
    QColor back, front = theme::color(Token::Ink);
    switch (m_kind) {
    case Kind::Plain:
    case Kind::Quick:
        back = theme::color(hot ? Token::Hover : Token::Background);
        break;
    case Kind::Danger:
        back = theme::color(hot ? Token::Hover : Token::Background);
        front = theme::color(Token::Red);
        break;
    case Kind::DangerWhite:
        back = theme::color(hot ? Token::Background : Token::White);
        front = theme::color(Token::Red);
        break;
    case Kind::White:
        back = theme::color(hot ? Token::Hover : Token::White);
        break;
    case Kind::Main:
    case Kind::Go:
        back = theme::color(hot ? Token::GreenDark : Token::Green);
        front = theme::color(Token::White);
        break;
    case Kind::DangerFill:
        back = theme::color(hot ? Token::RedDark : Token::Red);
        front = theme::color(Token::White);
        break;
    case Kind::Chip:
    case Kind::SmallChip:
        back = m_chip.isValid() ? m_chip : theme::color(Token::White);
        if (hot)
            back = back.darker(106);
        break;
    case Kind::Segment:
    case Kind::QuietSegment:
    case Kind::Step:
    case Kind::Number:
    case Kind::Nav:
        back = hot ? theme::color(Token::Hover) : QColor(Qt::transparent);
        break;
    case Kind::Link:
        front = theme::color(hot ? Token::GreenDark : Token::Green);
        break;
    }
    if (isCheckable() && isChecked()) {
        const bool quiet = m_kind == Kind::QuietSegment || m_kind == Kind::Nav;
        back = theme::color(m_kind == Kind::Nav ? Token::Selected : quiet ? Token::White : Token::Ink);
        front = theme::color(quiet ? Token::Ink : Token::White);
    }
    if (!isEnabled() && !(isCheckable() && isChecked())) {
        const bool big = m_kind == Kind::Go;
        if (m_kind != Kind::Segment && m_kind != Kind::QuietSegment && m_kind != Kind::Step && m_kind != Kind::Link)
            back = theme::color(big ? Token::GoDisabledBack : Token::DisabledBack);
        front = theme::color(big ? Token::GoDisabledText : Token::DisabledText);
    }

    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    if (back.isValid() && back.alpha() > 0) {
        p.setPen(Qt::NoPen);
        p.setBrush(back);
        const qreal radius = qMin<qreal>(look.radius, height() / 2.0);
        p.drawRoundedRect(rect(), radius, radius);
    }

    auto face = theme::font(look.pixels, look.weight);
    face.setUnderline(m_kind == Kind::Number); // angka yang bisa diklik untuk diubah
    const QFontMetrics metrics(face);
    const QSize cap = m_keyHint.isEmpty() ? QSize() : capSize(m_keyHint);
    const int gap = m_kind == Kind::Go ? 12 : 8;
    const int extra = (cap.isEmpty() ? 0 : gap + cap.width()) + (m_locked ? 24 : 0);
    const QString shown = metrics.elidedText(m_label, Qt::ElideRight, textRoom());
    const int textWidth = metrics.horizontalAdvance(shown);
    int x = m_kind == Kind::Link ? 0 : m_kind == Kind::Nav ? look.padding : (width() - textWidth - extra) / 2;
    if (m_locked) {
        p.drawPixmap(x, (height() - 17) / 2, theme::icon(theme::Icon::Lock, front, 17, devicePixelRatioF()));
        x += 24;
    }
    p.setPen(front);
    p.setFont(face);
    p.drawText(QRect(x, 0, textWidth + 4, height()), Qt::AlignVCenter | Qt::AlignLeft | Qt::TextSingleLine, shown);
    if (!cap.isEmpty())
        paintCap(p, QRect(QPoint(x + textWidth + gap, (height() - cap.height()) / 2), cap), m_keyHint);
}

void Button::keyPressEvent(QKeyEvent *event)
{
    if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter) {
        if (!event->isAutoRepeat())
            click();
        return;
    }
    QPushButton::keyPressEvent(event);
}

MoneyEdit::MoneyEdit(QWidget *parent) : QLineEdit(parent)
{
    setAlignment(Qt::AlignRight);
    connect(this, &QLineEdit::textEdited, this, &MoneyEdit::reformat);
}

void MoneyEdit::keyPressEvent(QKeyEvent *event)
{
    const bool shortcut = event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
    const auto text = event->text();
    if (!shortcut && !text.isEmpty() && text[0].isPrint() && !text[0].isDigit())
        event->accept();
    else
        QLineEdit::keyPressEvent(event);
}

Rupiah MoneyEdit::value() const
{
    return parseRupiah(text()).value_or(0);
}

void MoneyEdit::setValue(Rupiah value)
{
    setText(formatRupiah(value));
}

void MoneyEdit::reformat()
{
    // Hitung angka di kiri kursor, supaya kursor tetap di tempatnya setelah titik ditambahkan.
    const auto isDigit = [](QChar c) { return c >= u'0' && c <= u'9'; };
    const QString before = text();
    int digitsLeft = 0;
    QString digits;
    for (int i = 0; i < before.size(); ++i) {
        if (!isDigit(before[i]) || digits.size() == 12)
            continue;
        digits += before[i];
        if (i < cursorPosition())
            ++digitsLeft;
    }
    if (digits.isEmpty()) {
        clear();
        return;
    }
    const QString after = formatRupiah(digits.toLongLong());
    digitsLeft = qMax(0, digitsLeft - int(digits.size() - QString::number(digits.toLongLong()).size()));
    int position = 0;
    while (digitsLeft > 0 && position < after.size()) {
        if (isDigit(after[position]))
            --digitsLeft;
        ++position;
    }
    setText(after);
    setCursorPosition(position);
}

QtyEdit::QtyEdit(QWidget *parent) : QLineEdit(parent)
{
    setMaxLength(12);
}

void QtyEdit::setValue(Milli value)
{
    QString text = formatQty(value);
    setText(text.remove(u'.')); // tanpa titik ribuan, karena titik berarti koma desimal saat dibaca lagi
}

PinEdit::PinEdit(QWidget *parent) : QLineEdit(parent)
{
    setEchoMode(QLineEdit::Password);
    setMaxLength(6);
    setInputMethodHints(Qt::ImhDigitsOnly | Qt::ImhSensitiveData | Qt::ImhNoPredictiveText);
    setValidator(new QRegularExpressionValidator(QRegularExpression(u"[0-9]*"_s), this));
}

ChoiceButton::ChoiceButton(const QString &title, const QString &description, QWidget *parent) : Button(title, parent, Kind::White)
{
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    setTexts(title, description);
}

void ChoiceButton::setTexts(const QString &title, const QString &description)
{
    m_description = description;
    setLabel(title);
    setAccessibleDescription(description);
}

QSize ChoiceButton::sizeHint() const
{
    return {420, m_description.isEmpty() ? 72 : 96};
}

void ChoiceButton::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(QPen(theme::color(underMouse() ? Token::Green : Token::Line), 2));
    p.setBrush(theme::color(Token::White));
    p.drawRoundedRect(QRectF(rect()).adjusted(1, 1, -1, -1), 20, 20);
    p.setPen(theme::color(Token::Ink));
    p.setFont(theme::font(18, 700));
    const QRect inside = rect().adjusted(24, 18, -24, -16);
    p.drawText(inside, (m_description.isEmpty() ? Qt::AlignVCenter : Qt::AlignTop) | Qt::TextSingleLine, label());
    p.setPen(theme::color(Token::Soft));
    p.setFont(theme::font(15));
    p.drawText(inside, Qt::AlignBottom | Qt::TextWordWrap, m_description);
}

Segmented::Segmented(QWidget *parent, Look look) : QWidget(parent), m_look(look)
{
    const int margin = look == Look::Quiet ? 3 : 4;
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(margin, margin, margin, margin);
    layout->setSpacing(look == Look::Quiet ? 0 : 4);
    setSizePolicy(QSizePolicy::Preferred, QSizePolicy::Fixed);
}

void Segmented::setOptions(const QStringList &labels)
{
    const int old = current();
    while (m_buttons.size() > labels.size())
        delete m_buttons.takeLast();
    for (int i = 0; i < labels.size(); ++i) {
        if (i == m_buttons.size()) {
            auto *button = new Button({}, this, m_look == Look::Quiet ? Button::Kind::QuietSegment : Button::Kind::Segment);
            button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            button->installEventFilter(this);
            connect(button, &QPushButton::clicked, this, [this, i] {
                pick(i);
                emit clicked();
            });
            layout()->addWidget(button);
            m_buttons << button;
        }
        m_buttons[i]->setLabel(labels[i]);
    }
    setCurrent(qBound(0, old, int(labels.size()) - 1));
}

int Segmented::current() const
{
    return m_current;
}

void Segmented::pick(int index)
{
    const bool same = index == m_current;
    setCurrent(index); // klik di pilihan yang sudah aktif mematikan tandanya, jadi selalu dipasang lagi
    if (!same)
        emit changed(index);
}

void Segmented::setCurrent(int index)
{
    m_current = qMax(0, index);
    for (int i = 0; i < m_buttons.size(); ++i) {
        m_buttons[i]->setChecked(i == index);
        m_buttons[i]->setFocusPolicy(i == index ? Qt::TabFocus : Qt::NoFocus); // Tab berhenti sekali saja
    }
}

Button *Segmented::button(int index) const
{
    return m_buttons.value(index);
}

void Segmented::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.setPen(Qt::NoPen);
    // Quiet dipakai di atas lembar berwarna, jadi alasnya sedikit lebih gelap dari lembar itu.
    p.setBrush(m_look == Look::Quiet ? QColor(21, 51, 42, 28) : theme::color(Token::Background));
    p.drawRoundedRect(rect(), m_look == Look::Quiet ? 12 : 16, m_look == Look::Quiet ? 12 : 16);
}

bool Segmented::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::KeyPress) {
        const int key = static_cast<QKeyEvent *>(event)->key();
        const int step = key == Qt::Key_Left ? -1 : key == Qt::Key_Right ? 1 : 0;
        const int next = current() + step;
        if (step != 0) {
            if (next >= 0 && next < m_buttons.size() && m_buttons[next]->isEnabled()) {
                m_buttons[next]->setFocus(Qt::TabFocusReason);
                pick(next);
            }
            return true;
        }
    }
    return QWidget::eventFilter(object, event);
}

KeyCap::KeyCap(const QString &key, QWidget *parent) : QWidget(parent), m_key(key)
{
    setFixedSize(capSize(key));
}

QSize KeyCap::sizeHint() const
{
    return capSize(m_key);
}

void KeyCap::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    paintCap(p, rect(), m_key);
}

InputFrame::InputFrame(QLineEdit *edit, Border border, QWidget *parent) : QFrame(parent), m_edit(edit), m_border(border)
{
    m_edit->setParent(this);
    m_edit->setProperty("bare", true);
    m_edit->installEventFilter(this);
    setFocusProxy(m_edit);
}

void InputFrame::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const bool active = m_edit->hasFocus();
    p.setPen(QPen(theme::color(active || m_border == Border::Strong ? Token::Green : Token::Border), active ? 3 : 2));
    p.setBrush(theme::color(Token::White));
    const qreal radius = m_border == Border::Strong ? 16 : 13;
    p.drawRoundedRect(QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5), radius, radius);
}

bool InputFrame::eventFilter(QObject *object, QEvent *event)
{
    if (event->type() == QEvent::FocusIn || event->type() == QEvent::FocusOut)
        update();
    return QFrame::eventFilter(object, event);
}

SearchField::SearchField(Look look, const QString &keyHint, QWidget *parent)
    : InputFrame(new QLineEdit, look == Look::Scan ? Border::Strong : Border::Normal, parent)
{
    setFixedHeight(look == Look::Scan ? 52 : 42);
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(16, 0, 14, 0);
    layout->setSpacing(12);
    auto *picture = new QLabel(this);
    picture->setPixmap(theme::icon(look == Look::Scan ? theme::Icon::Scan : theme::Icon::Search, theme::color(Token::Ink), 22,
                                   devicePixelRatioF()));
    layout->addWidget(picture);
    edit()->setFont(theme::font(16));
    layout->addWidget(edit(), 1);
    if (!keyHint.isEmpty())
        layout->addWidget(new KeyCap(keyHint, this));
}

FitLabel::FitLabel(int pixels, int weight, QWidget *parent) : QLabel(parent), m_pixels(pixels), m_weight(weight)
{
    setTextFormat(Qt::PlainText);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
}

int FitLabel::fittedPixels() const
{
    int pixels = m_pixels;
    while (pixels > 14 && QFontMetrics(theme::font(pixels, m_weight)).horizontalAdvance(text()) > contentsRect().width())
        --pixels;
    return pixels;
}

QSize FitLabel::sizeHint() const
{
    const QFontMetrics metrics(theme::font(m_pixels, m_weight));
    return {metrics.horizontalAdvance(text()), metrics.height()};
}

QSize FitLabel::minimumSizeHint() const
{
    return {40, sizeHint().height()};
}

void FitLabel::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setPen(theme::color(isEnabled() ? Token::Ink : Token::DisabledText));
    p.setFont(theme::font(fittedPixels(), m_weight));
    p.drawText(contentsRect(), int(alignment()) | Qt::TextSingleLine, text());
}

Field::Field(const QString &label, QWidget *editor, QWidget *parent)
    : QWidget(parent), m_label(makeLabel(label, "caption", this)), m_error(makeLabel({}, "error", this)), m_editor(editor)
{
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(4);
    layout->addWidget(m_label);
    layout->addWidget(editor);
    layout->addWidget(m_error);
    for (auto *text : {m_label, m_error}) // label bisa memuat nama satuan yang panjang
        text->setWordWrap(true);
    m_error->hide();
    m_label->setBuddy(editor);
    setLabel(label);
}

void Field::setLabel(const QString &label)
{
    m_label->setText(label);
    m_editor->setAccessibleName(label);
}

void Field::setError(const QString &text)
{
    m_error->setText(text);
    m_error->setVisible(!text.isEmpty());
    m_editor->setProperty("error", !text.isEmpty());
    m_editor->setAccessibleDescription(text);
    m_editor->style()->unpolish(m_editor);
    m_editor->style()->polish(m_editor);
    if (!text.isEmpty())
        reveal(m_error);
}

QString Field::error() const
{
    return m_error->text();
}

QLabel *makeLabel(const QString &text, const char *role, QWidget *parent)
{
    auto *label = new QLabel(parent);
    label->setTextFormat(Qt::PlainText);
    label->setText(text);
    if (role)
        label->setProperty("role", QString::fromLatin1(role));
    return label;
}

QString breakablePath(const QString &path)
{
    return QDir::toNativeSeparators(path).replace(u'\\', u"\\\u200b"_s);
}

QFrame *makePanel(const char *panel, QWidget *parent)
{
    auto *frame = new QFrame(parent);
    frame->setProperty("panel", QString::fromLatin1(panel));
    return frame;
}

void setPanel(QFrame *frame, const char *panel)
{
    const auto name = QString::fromLatin1(panel);
    if (frame->property("panel").toString() == name)
        return;
    frame->setProperty("panel", name);
    frame->style()->unpolish(frame);
    frame->style()->polish(frame);
    frame->update();
}

ComboBox::ComboBox(QWidget *parent) : QComboBox(parent)
{
    // Lebarnya menurut tempatnya, bukan menurut isinya: nama printer jaringan bisa sangat panjang.
    setSizeAdjustPolicy(QComboBox::AdjustToMinimumContentsLengthWithIcon);
    setMinimumContentsLength(8);
}

void ComboBox::wheelEvent(QWheelEvent *event)
{
    event->ignore(); // diteruskan ke daftar yang bisa digulir di belakangnya
}

QScrollArea *makeScroll(QWidget *content, QWidget *parent)
{
    auto *area = new QScrollArea(parent);
    area->setWidgetResizable(true);
    area->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    area->setFocusPolicy(Qt::NoFocus);
    if (content)
        setScrollContent(area, content);
    // Qt hanya menggulir untuk Tab. Isian yang dituju Enter, atau yang ditolak waktu disimpan, juga harus terlihat.
    QObject::connect(qApp, &QApplication::focusChanged, area, [area](QWidget *, QWidget *now) {
        if (now && area->widget() && area->widget()->isAncestorOf(now) && QGuiApplication::mouseButtons() == Qt::NoButton)
            reveal(now);
    });
    return area;
}

void reveal(QWidget *widget)
{
    QScrollArea *area = nullptr;
    for (auto *parent = widget->parentWidget(); parent && !area; parent = parent->parentWidget()) {
        if (qobject_cast<Field *>(parent))
            widget = parent; // label dan pesannya ikut
        area = qobject_cast<QScrollArea *>(parent);
    }
    if (!area)
        return;
    QTimer::singleShot(0, area, [area, widget = QPointer(widget)] {
        QCoreApplication::sendPostedEvents(nullptr, QEvent::LayoutRequest); // pesan yang baru muncul mendapat tempatnya dulu
        if (!widget || !widget->isVisible())
            return;
        // ensureWidgetVisible cuma ngejar kursornya
        const QRect box(widget->mapTo(area->widget(), QPoint()), widget->size());
        area->ensureVisible(box.center().x(), box.center().y(), 0, box.height() / 2 + 12);
    });
}

void setScrollContent(QScrollArea *area, QWidget *content)
{
    if (auto *old = area->takeWidget()) { // bisa dipanggil dari tombol di dalamnya
        old->hide();
        old->setEnabled(false); // klik yang masih mengantre tidak berbuat apa-apa lagi
        old->setObjectName({});
        for (auto *child : old->findChildren<QWidget *>())
            child->setObjectName({});
        old->deleteLater();
    }
    area->setWidget(content); // Qt menyalakan latar abu-abu di sini
    content->setAutoFillBackground(false);
    area->viewport()->setAutoFillBackground(false);
}

} // namespace ks
