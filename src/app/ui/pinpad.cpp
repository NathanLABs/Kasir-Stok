#include "app/ui/pinpad.h"

#include "app/ui/controls.h"
#include "app/ui/theme.h"

#include <QGridLayout>
#include <QKeyEvent>
#include <QPainter>

using namespace Qt::StringLiterals;

namespace ks {

namespace {
constexpr int kDots = 44; // tinggi baris titik PIN
constexpr int kShortest = 4;
constexpr int kLongest = 6;
} // namespace

PinPad::PinPad(QWidget *parent) : QWidget(parent)
{
    setFocusPolicy(Qt::StrongFocus);
    setFixedWidth(276);
    auto *grid = new QGridLayout(this);
    grid->setContentsMargins(0, kDots, 0, 0);
    grid->setSpacing(8);
    const auto add = [&](const QString &label, const QString &name, int row, int column) {
        auto *button = new Button(label, this, Button::Kind::Quick);
        button->setObjectName(name);
        button->setFixedSize(86, 54);
        button->setFocusPolicy(Qt::NoFocus); // setelah diklik, keyboard tetap mengisi PIN
        grid->addWidget(button, row, column);
        return button;
    };
    for (int digit = 0; digit <= 9; ++digit) {
        const int row = digit == 0 ? 3 : (digit - 1) / 3;
        const int column = digit == 0 ? 1 : (digit - 1) % 3;
        connect(add(QString::number(digit), u"pin.%1"_s.arg(digit), row, column), &QPushButton::clicked, this,
                [this, digit] { push(QChar(u'0' + digit)); });
    }
    m_erase = add({}, u"pin.erase"_s, 3, 0);
    connect(m_erase, &QPushButton::clicked, this, &PinPad::erase);
    m_enter = add({}, u"pin.enter"_s, 3, 2);
    m_enter->setKind(Button::Kind::Main);
    connect(m_enter, &QPushButton::clicked, this, &PinPad::submit);
    retranslate();
    changed();
}

void PinPad::retranslate()
{
    m_erase->setLabel(tr("Hapus"));
    m_enter->setLabel(tr("Masuk"));
    setAccessibleName(tr("PIN"));
}

void PinPad::clear()
{
    m_pin.clear();
    changed();
}

void PinPad::push(QChar digit)
{
    if (m_pin.size() < kLongest)
        m_pin += digit;
    changed();
}

void PinPad::erase()
{
    m_pin.chop(1);
    changed();
}

void PinPad::submit()
{
    if (m_pin.size() < kShortest)
        return;
    const QString pin = std::exchange(m_pin, {});
    changed();
    emit submitted(pin);
}

void PinPad::changed()
{
    m_enter->setEnabled(m_pin.size() >= kShortest);
    update();
    if (!m_pin.isEmpty())
        emit edited();
}

// Enter atau Tab setelah karakter yang datang secepat scanner.
bool PinPad::endsScan(const QKeyEvent *event)
{
    if (event->timestamp() == 0) // bukan dari Windows, jadi kecepatannya tidak diketahui
        return false;
    const auto verdict = m_detector.end(qint64(event->timestamp()));
    if (verdict == ScanDetector::Verdict::Scan) {
        clear();
        emit scanned();
    }
    return verdict != ScanDetector::Verdict::Pass;
}

bool PinPad::event(QEvent *event)
{
    // Tab biasanya memindahkan fokus sebelum sampai ke keyPressEvent().
    if (event->type() == QEvent::KeyPress && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Tab && endsScan(static_cast<QKeyEvent *>(event)))
        return true;
    return QWidget::event(event);
}

void PinPad::keyPressEvent(QKeyEvent *event)
{
    const auto text = event->text();
    const bool enter = event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter;
    if (enter && endsScan(event))
        return;
    if (text.size() == 1 && text[0].isPrint()) {
        m_detector.key(text[0], qint64(event->timestamp()));
        (void)m_detector.expire(qint64(event->timestamp())); // angkanya tetap masuk; di sini tidak ada yang ditahan
    }
    if (text.size() == 1 && text[0] >= u'0' && text[0] <= u'9')
        push(text[0]);
    else if (event->key() == Qt::Key_Backspace)
        erase();
    else if (enter)
        submit();
    else
        QWidget::keyPressEvent(event);
}

void PinPad::changeEvent(QEvent *event)
{
    if (event->type() == QEvent::LanguageChange)
        retranslate();
    QWidget::changeEvent(event);
}

void PinPad::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    const int shown = qMax(kShortest, length());
    const int gap = 24;
    qreal x = (width() - (shown - 1) * gap) / 2.0;
    for (int i = 0; i < shown; ++i, x += gap) {
        const bool filled = i < length();
        p.setPen(QPen(theme::color(filled ? theme::Token::Green : theme::Token::Border), 2));
        p.setBrush(filled ? theme::color(theme::Token::Green) : theme::color(theme::Token::White));
        p.drawEllipse(QPointF(x, 16), 7, 7);
    }
}

} // namespace ks
