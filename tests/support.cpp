#include "support.h"

#include <QTest>

using namespace ks;

QDateTime at(const char *iso)
{
    return QDateTime::fromString(QString::fromLatin1(iso), Qt::ISODate);
}

TestShop::TestShop()
{
    reopenDb();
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
