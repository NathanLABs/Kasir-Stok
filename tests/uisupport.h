#pragma once

#include "app/appcontext.h"
#include "app/language.h"
#include "app/sound.h"
#include "app/ui/dialog.h"
#include "app/ui/theme.h"
#include "support.h"

#include <QApplication>
#include <QTest>

#include <functional>

class QLabel;

// Aplikasi yang terbuka di toko contoh: Bu Siti (1234), Rina (5678), dan 24 barang dari mockup.
struct UiShop
{
    enum class Fill { Nothing, People, Items }; // kosong, hanya pengguna, atau lengkap dengan barang
    explicit UiShop(Fill fill = Fill::Items);
    ~UiShop();

    void reopen(); // seperti menutup dan membuka lagi aplikasi
    qint64 id(const char *key) const { return ids.value(QString::fromLatin1(key)); }
    ks::User owner() const;
    ks::User cashier() const;
    ks::Item item(const char *key) const { return *context->catalog().item(id(key)); }
    SampleDay sampleDay(SampleDay::Part part = SampleDay::Full);

    QTemporaryDir dir;
    FixedClock *clock = nullptr; // milik context
    std::unique_ptr<ks::AppContext> context;
    QHash<QString, qint64> ids;
    QList<ks::Beep> beeps; // dicatat, tidak dibunyikan

    // Printer pura-pura: struknya dicatat, dan hasilnya bisa diatur sebelum mencetak.
    QList<ks::Receipt> printed;
    QList<int> printedPaper; // 58 atau 80
    std::optional<ks::Error> printError;
    int printDelayMs = 0;
};

ks::Receipt sampleReceipt(); // transaksi 0047 dari mockup

// Jalankan sesuatu begitu dialog berikutnya terbuka. Dialog yang tidak ditutup dianggap gagal.
void whenDialog(const std::function<void(ks::Dialog *)> &action);

// Cari satu widget menurut nama objeknya; gagal dengan jelas kalau tidak ada.
template <class T>
T *find(const QWidget *root, const QString &name)
{
    auto *found = root->findChild<T *>(name);
    if (!found)
        qFatal("Tidak ada %s bernama %s", T::staticMetaObject.className(), qPrintable(name));
    return found;
}

void clickOn(QWidget *widget);
// Klik di satu titik layar, seperti mouse sungguhan: mengenai apa pun yang sedang ada di situ.
void clickAt(const QPoint &global);
QPoint middleOf(const QWidget *widget); // di layar
int seenPercent(const QWidget *widget); // bagian dari lebarnya yang benar-benar terlihat
bool seenWhole(const QWidget *widget);  // tidak ada bagian yang tergulir atau terpotong
QLabel *labelSaying(const QWidget *root, const QString &text); // kosong kalau tidak ada

// Jeda klik dua kali seperti di Windows, selama tes yang memeriksanya.
struct HumanClicks
{
    HumanClicks() { QApplication::setDoubleClickInterval(400); }
    ~HumanClicks() { QApplication::setDoubleClickInterval(0); }
    void wait() const { QTest::qWait(450); }
};
void typeInto(QWidget *edit, const QString &text); // mengganti isinya
QString toastText(const QWidget *anywhere); // kosong kalau tidak ada pesan
QStringList visibleTexts(const QWidget *root); // teks semua label dan tombol yang terlihat

#define KS_UI_TEST_MAIN(Class)                                                                                         \
    int main(int argc, char *argv[])                                                                                   \
    {                                                                                                                  \
        QApplication app(argc, argv);                                                                                  \
        ks::theme::apply(app);                                                                                         \
        QApplication::setDoubleClickInterval(0); /* robotnya mengklik jauh lebih cepat dari orang */                   \
        Class test;                                                                                                    \
        return QTest::qExec(&test, argc, argv);                                                                        \
    }
