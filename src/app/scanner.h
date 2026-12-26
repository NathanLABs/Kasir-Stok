#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>
#include <optional>

class QKeyEvent;
class QLineEdit;

namespace ks {

// scanner dikenali dari kecepatan ketiknya
class ScanDetector
{
public:
    enum class Verdict {
        Pass,
        Swallow,
        Scan
    };

    Verdict key(QChar c, qint64 ms);
    Verdict end(qint64 ms);
    QString code() const { return m_code; }

    QString expire(qint64 ms);

    bool startsBurst() const { return m_burst.size() == 1; }

    static constexpr int kFastMs = 35;
    static constexpr int kPatienceMs = 100;
    static constexpr int kShortest = 4;

private:
    bool within(qint64 ms, int limit) const { return ms >= m_last && ms - m_last <= limit; }

    QString m_series;
    QString m_burst;
    qsizetype m_longest = 0;
    QString m_rejected;
    QString m_code;
    qint64 m_last = 0;
    bool m_justScanned = false;
};

class ScannerFilter : public QObject
{
    Q_OBJECT
public:
    explicit ScannerFilter(QObject *parent = nullptr);

    void setActive(bool active);
    void setTypingTarget(std::function<QLineEdit *()> target) { m_target = std::move(target); }

signals:
    void scanned(const QString &code);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    struct Before
    {
        QPointer<QLineEdit> edit;
        QString text;
        int cursor = 0;
        int selectionStart = -1;
        int selectionLength = 0;
    };

    bool handle(QKeyEvent *event);
    void remember();
    void restore(const std::optional<Before> &before);
    void giveBack(const QString &typed);
    void waitedLongEnough();

    ScanDetector m_detector;
    QTimer m_patience;
    std::function<QLineEdit *()> m_target;
    std::optional<Before> m_before;
    std::optional<Before> m_start;
    bool m_active = false;
};

} // namespace ks
