#include "app/smoke.h"

#include "app/backupscheduler.h"
#include "app/mainwindow.h"
#include "app/receipt/receiptpainter.h"

#include <QApplication>
#include <QDir>
#include <QTextStream>

#include <windows.h>

#include <psapi.h>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

QStringList loadedModules()
{
    HMODULE modules[1024];
    DWORD bytes = 0;
    QStringList names;
    if (!EnumProcessModules(GetCurrentProcess(), modules, sizeof modules, &bytes))
        return names;
    for (DWORD i = 0; i < qMin<DWORD>(bytes / sizeof(HMODULE), 1024); ++i) {
        wchar_t path[MAX_PATH * 2];
        if (GetModuleFileNameW(modules[i], path, DWORD(std::size(path))))
            names << QString::fromWCharArray(path);
    }
    return names;
}

QString trySelling(AppContext &context, const QDir &folder)
{
    NewShop shop;
    shop.info = {u"Toko Uji"_s, u"Jl. Contoh No. 1"_s, {}, u"Terima kasih"_s};
    shop.ownerName = u"Pemilik Uji"_s;
    shop.ownerPin = u"1234"_s;
    shop.recoveryCode = AuthService::newRecoveryCode();
    shop.language = u"id"_s;
    shop.categories = {u"Sembako"_s};
    const auto owner = context.createShop(shop);
    if (!owner.ok())
        return u"toko: "_s + owner.error().detail;
    context.user = owner.value();

    ItemDraft draft;
    draft.name = u"Mi goreng instan"_s;
    draft.categoryId = context.catalog().categories().first().id;
    draft.units = {ItemUnit{0, u"pcs"_s, 1000, true, 3500, u"8990000001280"_s}};
    const auto item = context.catalog().saveItem(draft, context.actor());
    if (!item.ok())
        return u"barang: "_s + item.error().detail;
    const auto unit = context.catalog().item(item.value())->base().id;
    if (const auto stocked = context.stock().receive(item.value(), unit, 10'000, 29'500, context.actor()); !stocked.ok())
        return u"stok: "_s + stocked.error().detail;

    if (!context.shifts().open(0, context.actor()).ok())
        return u"buka kasir"_s;

    Cart cart = Cart::fresh();
    cart.lines << CartLine{item.value(), unit, 2000};
    const auto sold = context.sales().finalize(cart, {PayMethod::Cash, 10'000}, {7000}, context.actor());
    if (!sold.ok() || sold.value().change != 3000 || context.catalog().item(item.value())->stockQty != 8000)
        return u"penjualan"_s;
    if (const auto pdf = saveReceiptPdf(*context.sales().receipt(sold.value().saleId), 58, folder.filePath(u"struk.pdf"_s)); !pdf.ok())
        return u"PDF: "_s + pdf.error().detail;

    MainWindow window(context);
    window.resize(1366, 688);
    window.enter(owner.value());
    window.show();
    for (int i = 0; i < 20; ++i)
        QCoreApplication::processEvents(QEventLoop::AllEvents, 20);
    if (!window.grab().save(folder.filePath(u"layar.png"_s)))
        return u"gambar layar"_s;

    context.scheduler().run();
    context.scheduler().waitIdle();
    const auto backups = context.backup().daily();
    if (backups.isEmpty() || !context.backup().inspect(backups.first().path).ok())
        return u"cadangan"_s;
    return {};
}

} // namespace

int runSmoke(const QString &dataDir)
{
    const QDir folder(dataDir);
    if (qEnvironmentVariableIsEmpty("KASIRSTOK_DATA_DIR") || !folder.isEmpty(QDir::AllEntries | QDir::NoDotAndDotDot))
        return 2; // jangan pakai data toko asli
    QDir().mkpath(dataDir);
    auto context = AppContext::open(dataDir);
    if (!context.ok())
        return 3;
    const auto problem = trySelling(*context.value(), folder);

    QFile report(folder.filePath(u"smoke.txt"_s));
    if (!report.open(QIODevice::WriteOnly | QIODevice::Text))
        return 4;
    QTextStream out(&report);
    out << "versi " << QCoreApplication::applicationVersion() << "\nhasil " << (problem.isEmpty() ? u"berhasil"_s : problem) << '\n';
    for (const auto &module : loadedModules())
        out << "modul " << module << '\n';
    return problem.isEmpty() ? 0 : 1;
}

} // namespace ks
