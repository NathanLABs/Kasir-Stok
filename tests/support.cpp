#include "support.h"

#include <QTest>

using namespace ks;

QDateTime at(const char *iso)
{
    return QDateTime::fromString(QString::fromLatin1(iso), Qt::ISODate);
}

namespace {
constexpr int kFastRounds = 1000; // hash PIN yang cepat, khusus tes
}

TestShop::TestShop()
{
    TestShop::reopenDb();
}

TestShop::~TestShop() = default;

void TestShop::closeDb()
{
    db.reset();
}

void TestShop::reopenDb()
{
    auto opened = Database::open(path());
    if (!opened.ok())
        qFatal("Toko contoh tidak bisa dibuka: %s", qPrintable(opened.error().detail));
    db = opened.take();
}

qint64 TestShop::number(const QString &sql) const
{
    Query q(*db, sql);
    return q.next() ? q.i64(0) : -1;
}

bool TestShop::exec(const QString &sql) const
{
    return Query(*db, sql).ok();
}

Shop::Shop()
{
    Shop::reopenDb();
    auto code = auth->createOwner(QStringLiteral("Bu Siti"), QStringLiteral("1234"));
    if (!code.ok())
        qFatal("Pemilik contoh gagal dibuat");
    recoveryCode = code.value();
    ownerId = number(QStringLiteral("SELECT id FROM users WHERE role = 1"));
    auto rina = auth->addCashier(QStringLiteral("Rina"), QStringLiteral("5678"), owner());
    if (!rina.ok())
        qFatal("Kasir contoh gagal dibuat");
    cashierId = rina.value();
    catalog->seedCategories({QStringLiteral("Sembako"), QStringLiteral("Minuman"), QStringLiteral("Jajanan"),
                             QStringLiteral("Kebersihan"), QStringLiteral("Lainnya")});
}

qint64 Shop::category(const QString &name) const
{
    for (const auto &c : catalog->categories()) {
        if (c.name == name)
            return c.id;
    }
    qFatal("Kategori %s tidak ada", qPrintable(name));
    return 0;
}

qint64 Shop::addItem(const QString &name, Rupiah price, const QString &barcode, SellKind kind, const QString &unit)
{
    ItemDraft draft;
    draft.name = name;
    draft.categoryId = category(QStringLiteral("Sembako"));
    draft.kind = kind;
    draft.units = {ItemUnit{0, unit, 1000, true, price, barcode}};
    const auto saved = catalog->saveItem(draft, owner());
    if (!saved.ok())
        qFatal("%s gagal disimpan: %s", qPrintable(name), qPrintable(errorText(saved.error())));
    return saved.value();
}

void Shop::closeDb()
{
    catalog.reset();
    auth.reset();
    TestShop::closeDb();
}

void Shop::reopenDb()
{
    closeDb();
    TestShop::reopenDb();
    auth = std::make_unique<AuthService>(*db, clock, kFastRounds);
    catalog = std::make_unique<CatalogService>(*db, clock, *auth);
}
