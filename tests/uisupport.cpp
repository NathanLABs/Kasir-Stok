#include "uisupport.h"

#include "app/google/googlesheets.h"
#include "app/receipt/paperpainter.h"

#include <QAbstractButton>
#include <QLabel>
#include <QTimer>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {
constexpr int kFastRounds = 1000;
}

UiShop::UiShop(Fill fill, bool drawerOpen, const GoogleConfig &googleConfig) : google(googleConfig)
{
    setBeepPlayer([this](Beep beep) { beeps << beep; });
    reopen();
    if (fill == Fill::Nothing)
        return;
    if (!context->auth().createOwner(u"Bu Siti"_s, u"1234"_s).ok())
        qFatal("Pemilik contoh gagal dibuat");
    context->user = owner();
    if (!context->auth().addCashier(u"Rina"_s, u"5678"_s, context->actor()).ok())
        qFatal("Kasir contoh gagal dibuat");
    (void)context->settings().setShop({u"Toko Berkah"_s, u"Jl. Melati No. 8"_s, u"0812 0000 0000"_s,
                                       u"Terima kasih sudah berbelanja"_s});
    context->catalog().seedCategories(defaultCategories());
    if (drawerOpen && !context->shifts().open(200'000, {cashier().id}).ok())
        qFatal("Kasir contoh tidak bisa dibuka");
    if (fill == Fill::Items)
        ids = seedMockItems(context->catalog(), context->stock(), context->actor());
}

UiShop::~UiShop()
{
    setBeepPlayer({});
}

void UiShop::reopen()
{
    auto time = std::make_unique<FixedClock>();
    if (clock)
        time->t = clock->t;
    clock = time.get();
    const auto user = context ? context->user : std::nullopt;
    context.reset();
    auto opened = AppContext::open(dir.path(), std::move(time), kFastRounds);
    if (!opened.ok())
        qFatal("Toko contoh tidak bisa dibuka: %s", qPrintable(opened.error().detail));
    context = opened.take();
    context->user = user;
    context->google().setConfig(google);
    context->printer().setSender([this](const PaperPainter &, const QString &) {
        QThread::msleep(printDelayMs);
        return printError;
    });
    QObject::connect(&context->printer(), &ReceiptPrinter::sending, qApp, [this](const Receipt &receipt, const ReceiptSettings &settings) {
        printed << receipt;
        printedPaper << settings.paperMm;
    });
    QObject::connect(&context->printer(), &ReceiptPrinter::sendingSlip, qApp, [this](const PaperPainter &slip) { slips << slip.lines(); });
}

Receipt sampleReceipt()
{
    Receipt r;
    r.shop = {u"Toko Berkah"_s, u"Jl. Melati No. 8"_s, u"0812 0000 0000"_s, u"Terima kasih sudah berbelanja"_s};
    r.saleId = 47;
    r.number = 47;
    r.at = QDateTime({2026, 12, 23}, {14, 7});
    r.cashier = u"Rina"_s;
    r.lines = {{u"Beras ramos"_s, u"kg"_s, 3000, 15000, 45000},
               {u"Minyak goreng 1 L"_s, u"pcs"_s, 2000, 22000, 44000},
               {u"Mi goreng instan"_s, u"pcs"_s, 5000, 3500, 17500}};
    r.subtotal = 106'500;
    r.discount = 1500;
    r.total = 105'000;
    r.tendered = 150'000;
    r.change = 45'000;
    return r;
}

SampleDay UiShop::sampleDay(SampleDay::Part part)
{
    auto &c = *context;
    return playSampleDay({*clock, c.catalog(), c.stock(), c.sales(), c.shifts(), c.customers(), c.returns(), ids, {owner().id}, {cashier().id}}, part);
}

User UiShop::owner() const
{
    return context->auth().users().last();
}

User UiShop::cashier() const
{
    return context->auth().users().first();
}

void whenDialog(const std::function<void(Dialog *)> &action)
{
    auto *timer = new QTimer(qApp);
    timer->setProperty("tries", 0);
    QObject::connect(timer, &QTimer::timeout, qApp, [timer, action] {
        auto *dialog = qobject_cast<Dialog *>(QApplication::activeModalWidget());
        if (!dialog || !dialog->isVisible()) {
            const int tries = timer->property("tries").toInt() + 1;
            timer->setProperty("tries", tries);
            if (tries > 1000) {
                timer->deleteLater();
                QFAIL("Dialog yang ditunggu tidak terbuka");
            }
            return;
        }
        if (const int waited = timer->property("waited").toInt(); !dialog->isActiveWindow() && waited < 200) {
            timer->setProperty("waited", waited + 1);
            return;
        }
        timer->stop();
        timer->deleteLater();
        const QPointer<Dialog> guard(dialog);
        action(dialog);
        QMetaObject::invokeMethod(qApp, [] {}, Qt::QueuedConnection);
        if (guard && guard->isVisible()) {
            guard->reject();
            QFAIL("Dialog masih terbuka setelah tindakan tes");
        }
    });
    timer->start(5);
}

void clickOn(QWidget *widget)
{
    QCoreApplication::processEvents();
    if (!widget->isVisible() || !widget->isEnabled())
        qFatal("%s tidak bisa diklik (terlihat %d, aktif %d)", qPrintable(widget->objectName()), widget->isVisible(),
               widget->isEnabled());
    QTest::mouseClick(widget, Qt::LeftButton);
}

void clickAt(const QPoint &global)
{
    QCoreApplication::processEvents();
    auto *window = QApplication::activeModalWidget() ? QApplication::activeModalWidget() : QApplication::activeWindow();
    if (!window)
        qFatal("Tidak ada jendela yang aktif");
    if (window->geometry().contains(global))
        QTest::mouseClick(window->windowHandle(), Qt::LeftButton, {}, window->mapFromGlobal(global), 10);
}

QPoint middleOf(const QWidget *widget)
{
    QCoreApplication::processEvents();
    return widget->mapToGlobal(widget->rect().center());
}

int seenPercent(const QWidget *widget)
{
    QCoreApplication::processEvents();
    return widget->width() > 0 ? 100 * widget->visibleRegion().boundingRect().width() / widget->width() : 0;
}

bool seenWhole(const QWidget *widget)
{
    QTest::qWait(0);
    return widget->visibleRegion().boundingRect() == widget->rect();
}

QLabel *labelSaying(const QWidget *root, const QString &text)
{
    for (auto *label : root->findChildren<QLabel *>()) {
        if (label->text() == text)
            return label;
    }
    return nullptr;
}

void typeInto(QWidget *edit, const QString &text)
{
    if (!edit->isVisible() || !edit->isEnabled())
        qFatal("%s tidak bisa diisi", qPrintable(edit->objectName()));
    edit->setFocus();
    QTest::keyClick(edit, Qt::Key_A, Qt::ControlModifier);
    QTest::keyClick(edit, Qt::Key_Backspace); // jangan pakai Del, di kolom cari yang kosong itu menghapus baris keranjang
    QTest::keyClicks(edit, text);
}

QString toastText(const QWidget *anywhere)
{
    const auto *label = anywhere->window()->findChild<QLabel *>(u"toast"_s);
    return label && label->isVisible() ? label->text() : QString();
}

QStringList visibleTexts(const QWidget *root)
{
    QCoreApplication::processEvents();
    QStringList texts;
    for (const auto *widget : root->findChildren<QWidget *>()) {
        if (!widget->isVisibleTo(root))
            continue;
        QString text;
        if (const auto *label = qobject_cast<const QLabel *>(widget))
            text = label->text();
        else if (const auto *button = qobject_cast<const Button *>(widget))
            text = button->label();
        else if (const auto *other = qobject_cast<const QAbstractButton *>(widget))
            text = other->text();
        if (!text.isEmpty())
            texts << text;
    }
    return texts;
}
