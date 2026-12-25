#include "app/scanner.h"

#include <QApplication>
#include <QKeyEvent>
#include <QLineEdit>

#include <limits>

#include <windows.h>

namespace ks {

namespace {
constexpr qint64 kForever = std::numeric_limits<qint64>::max();
}

ScanDetector::Verdict ScanDetector::key(QChar c, qint64 ms)
{
    const bool fast = !m_series.isEmpty() && within(ms, kFastMs);
    if (!within(ms, kPatienceMs)) {
        m_burst.clear();
        m_longest = 0;
    }
    m_last = ms;
    m_justScanned = false;
    m_burst += c;
    if (fast) {
        m_series += c;
        m_longest = qMax(m_longest, m_series.size());
        return Verdict::Swallow;
    }
    if (m_series.size() > 1)
        m_rejected += m_series;
    m_series = c;
    return Verdict::Pass;
}

ScanDetector::Verdict ScanDetector::end(qint64 ms)
{
    const bool soon = within(ms, kPatienceMs);
    if (m_justScanned && soon)
        return Verdict::Swallow; // sebagian scanner mengirim dua akhiran, misalnya CR lalu LF
    m_justScanned = false;
    const auto series = std::exchange(m_series, {});
    const auto burst = std::exchange(m_burst, {});
    if (std::exchange(m_longest, 0) >= kShortest && soon) {
        m_code = burst; // jeda di tengah kode tidak memotongnya
        m_last = ms;
        m_justScanned = true;
        return Verdict::Scan;
    }
    if (series.size() > 1)
        m_rejected += series;
    return Verdict::Pass;
}

QString ScanDetector::expire(qint64 ms)
{
    if (m_series.size() > 1 && !within(ms, kPatienceMs))
        m_rejected += std::exchange(m_series, {});
    if (!within(ms, kPatienceMs)) {
        m_burst.clear();
        m_longest = 0;
    }
    return std::exchange(m_rejected, {});
}

ScannerFilter::ScannerFilter(QObject *parent) : QObject(parent)
{
    m_patience.setSingleShot(true);
    m_patience.setTimerType(Qt::PreciseTimer);
    connect(&m_patience, &QTimer::timeout, this, &ScannerFilter::waitedLongEnough);
    qApp->installEventFilter(this);
}

void ScannerFilter::setActive(bool active)
{
    if (m_active && !active) {
        m_patience.stop();
        giveBack(m_detector.expire(kForever));
    }
    m_active = active;
}

bool ScannerFilter::eventFilter(QObject *object, QEvent *event)
{
    // Tiap ketikan sampai ke jendela dulu, baru ke isiannya. Cukup dicegat satu kali di jendelanya.
    if (m_active && event->type() == QEvent::KeyPress && object->isWindowType())
        return handle(static_cast<QKeyEvent *>(event));
    return false;
}

bool ScannerFilter::handle(QKeyEvent *event)
{
    switch (event->key()) {
    case Qt::Key_Shift: // scanner menekannya untuk huruf besar
    case Qt::Key_Control:
    case Qt::Key_Alt:
    case Qt::Key_AltGr:
    case Qt::Key_Meta:
    case Qt::Key_CapsLock:
    case Qt::Key_NumLock:
        return false;
    default:
        break;
    }
    const auto ms = qint64(event->timestamp());
    const bool plain = !event->isAutoRepeat() && !(event->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier));
    if (plain && (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter || event->key() == Qt::Key_Tab)) {
        const auto verdict = m_detector.end(ms);
        m_patience.stop();
        giveBack(m_detector.expire(ms));
        if (verdict == ScanDetector::Verdict::Scan) {
            restore(m_start); // bagian sebelum jedanya sempat masuk sebagai ketikan
            emit scanned(m_detector.code());
        }
        return verdict != ScanDetector::Verdict::Pass;
    }
    const auto text = event->text();
    if (!plain || text.size() != 1 || !text[0].isPrint()) {
        m_patience.stop();
        giveBack(m_detector.expire(kForever)); // urutannya tetap: yang ditahan dulu, baru tombol ini
        return false;
    }
    const auto verdict = m_detector.key(text[0], ms);
    if (verdict == ScanDetector::Verdict::Pass) {
        m_patience.stop();
        giveBack(m_detector.expire(ms));
        remember();
        if (m_detector.startsBurst())
            m_start = m_before;
        return false;
    }
    restore(m_before);
    m_patience.start(ScanDetector::kPatienceMs + 5);
    return true;
}

void ScannerFilter::remember()
{
    m_before.reset();
    auto *edit = qobject_cast<QLineEdit *>(QApplication::focusWidget());
    if (!edit && m_target)
        edit = m_target();
    if (edit)
        m_before = Before{edit, edit->text(), edit->cursorPosition(), edit->selectionStart(), int(edit->selectedText().size())};
}

// Menghapus karakter yang terlanjur masuk.
void ScannerFilter::restore(const std::optional<Before> &before)
{
    if (!before || !before->edit || before->edit->text() == before->text)
        return;
    auto *edit = before->edit.data();
    edit->setText(before->text);
    if (before->selectionLength > 0)
        edit->setSelection(before->selectionStart, before->selectionLength);
    else
        edit->setCursorPosition(before->cursor);
}

void ScannerFilter::giveBack(const QString &typed)
{
    if (!typed.isEmpty() && m_before && m_before->edit)
        m_before->edit->insert(typed);
}

void ScannerFilter::waitedLongEnough()
{
    // Aplikasi sempat sibuk dan lanjutan scannya masih mengantre di Windows: tunggu sampai terbaca.
    if (HIWORD(GetQueueStatus(QS_KEY)) & QS_KEY) {
        m_patience.start(5);
        return;
    }
    giveBack(m_detector.expire(kForever));
}

} // namespace ks
