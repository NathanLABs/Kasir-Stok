#pragma once

#include <QObject>
#include <QPointer>
#include <QTimer>

#include <functional>
#include <optional>

class QKeyEvent;
class QLineEdit;

namespace ks {

// Membedakan scanner dari orang yang mengetik, hanya dari waktunya: scanner mengirim karakternya dalam 35 milidetik dan
// menutupnya dengan Enter atau Tab. Scanner yang tersendat di tengah kode tetap satu scan. Tidak mengenal layar.
class ScanDetector
{
public:
    enum class Verdict {
        Pass,    // ketikan biasa
        Swallow, // tahan dulu, mungkin bagian dari scan
        Scan     // selesai; isinya di code()
    };

    Verdict key(QChar c, qint64 ms);
    Verdict end(qint64 ms); // Enter atau Tab
    QString code() const { return m_code; }

    // Karakter yang ditahan dan ternyata bukan scan, termasuk karakter pertamanya. Hanya diberikan sekali.
    // Panggil setelah key() dan end(), dan setelah menunggu kPatienceMs.
    QString expire(qint64 ms);

    // Benar kalau karakter terakhir memulai deretan baru: sebelumnya sudah diam lebih lama dari kPatienceMs.
    bool startsBurst() const { return m_burst.size() == 1; }

    static constexpr int kFastMs = 35;
    static constexpr int kPatienceMs = 100;
    static constexpr int kShortest = 4;

private:
    bool within(qint64 ms, int limit) const { return ms >= m_last && ms - m_last <= limit; }

    QString m_series; // yang cepat berturut-turut
    QString m_burst;  // semuanya sejak terakhir diam; berisi seluruh kodenya kalau ternyata scan
    qsizetype m_longest = 0; // deretan cepat terpanjang di dalamnya
    QString m_rejected;
    QString m_code;
    qint64 m_last = 0;
    bool m_justScanned = false;
};

// Mengubah ketikan scanner menjadi satu sinyal, di jendela mana pun kursornya berada. Isian yang sedang aktif
// tidak ikut terisi, dan Enter dari scanner tidak menekan tombol apa pun.
class ScannerFilter : public QObject
{
    Q_OBJECT
public:
    explicit ScannerFilter(QObject *parent = nullptr);

    void setActive(bool active); // tidak aktif: scanner mengetik seperti keyboard biasa
    // Isian yang menerima huruf yang diketik selagi kursornya di tombol. Boleh kosong.
    void setTypingTarget(std::function<QLineEdit *()> target) { m_target = std::move(target); }

signals:
    void scanned(const QString &code);

protected:
    bool eventFilter(QObject *object, QEvent *event) override;

private:
    struct Before // isian sebelum karakter pertama
    {
        QPointer<QLineEdit> edit;
        QString text;
        int cursor = 0;
        int selectionStart = -1;
        int selectionLength = 0;
    };

    bool handle(QKeyEvent *event); // true: tidak diteruskan ke isian
    void remember();
    void restore(const std::optional<Before> &before);
    void giveBack(const QString &typed);
    void waitedLongEnough();

    ScanDetector m_detector;
    QTimer m_patience;
    std::function<QLineEdit *()> m_target;
    std::optional<Before> m_before;
    std::optional<Before> m_start; // sebelum karakter pertama deretannya
    bool m_active = false;
};

} // namespace ks
