#pragma once

#include "app/appcontext.h"
#include "app/google/config.h"
#include "app/language.h"
#include "app/sound.h"
#include "app/ui/dialog.h"
#include "app/ui/theme.h"
#include "support.h"

#include <QApplication>
#include <QTest>

#include <functional>

class QLabel;

struct UiShop
{
    enum class Fill { Nothing, People, Items };
    explicit UiShop(Fill fill = Fill::Items, bool drawerOpen = true, const ks::GoogleConfig &google = {});
    ~UiShop();

    void reopen();
    qint64 id(const char *key) const { return ids.value(QString::fromLatin1(key)); }
    ks::User owner() const;
    ks::User cashier() const;
    ks::Item item(const char *key) const { return *context->catalog().item(id(key)); }
    SampleDay sampleDay(SampleDay::Part part = SampleDay::Full);

    ks::GoogleConfig google; // kosong = tanpa menu Google
    QTemporaryDir dir;
    FixedClock *clock = nullptr;
    std::unique_ptr<ks::AppContext> context;
    QHash<QString, qint64> ids;
    QList<ks::Beep> beeps;

    QList<ks::Receipt> printed;
    QList<int> printedPaper;
    QList<QStringList> slips;
    std::optional<ks::Error> printError;
    int printDelayMs = 0;
};

ks::Receipt sampleReceipt();

// dijalankan begitu dialog berikutnya terbuka
void whenDialog(const std::function<void(ks::Dialog *)> &action);

template <class T>
T *find(const QWidget *root, const QString &name)
{
    auto *found = root->findChild<T *>(name);
    if (!found)
        qFatal("Tidak ada %s bernama %s", T::staticMetaObject.className(), qPrintable(name));
    return found;
}

void clickOn(QWidget *widget);
void clickAt(const QPoint &global);
QPoint middleOf(const QWidget *widget);
int seenPercent(const QWidget *widget);
bool seenWhole(const QWidget *widget);
QLabel *labelSaying(const QWidget *root, const QString &text);

struct HumanClicks
{
    HumanClicks() { QApplication::setDoubleClickInterval(400); }
    ~HumanClicks() { QApplication::setDoubleClickInterval(0); }
    void wait() const { QTest::qWait(450); }
};
void typeInto(QWidget *edit, const QString &text);
QString toastText(const QWidget *anywhere);
QStringList visibleTexts(const QWidget *root);

#define KS_UI_TEST_MAIN(Class)                                                                                         \
    int main(int argc, char *argv[])                                                                                   \
    {                                                                                                                  \
        QApplication app(argc, argv);                                                                                  \
        ks::theme::apply(app);                                                                                         \
        QApplication::setDoubleClickInterval(0);                   \
        Class test;                                                                                                    \
        return QTest::qExec(&test, argc, argv);                                                                        \
    }
