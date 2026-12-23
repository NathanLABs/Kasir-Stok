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
}

void Shop::closeDb()
{
    auth.reset();
    TestShop::closeDb();
}

void Shop::reopenDb()
{
    closeDb();
    TestShop::reopenDb();
    auth = std::make_unique<AuthService>(*db, clock, kFastRounds);
}
