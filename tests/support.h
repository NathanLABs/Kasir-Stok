#pragma once

#include "core/clock.h"
#include "core/database.h"

#include <QDateTime>
#include <QString>
#include <QTemporaryDir>

#include <memory>

// Jam yang bisa diatur tes. Awalnya 23 Desember 2026 pukul 07.00 waktu komputer.
class FixedClock : public ks::Clock
{
public:
    QDateTime t{QDate(2026, 12, 23), QTime(7, 0)};
    QDateTime now() const override { return t; }
};

QDateTime at(const char *iso); // "2026-12-23T23:59:50" menurut waktu komputer

// Toko contoh di folder sementara. Tidak pernah menyentuh data asli.
struct TestShop
{
    TestShop();
    ~TestShop();

    QString path() const { return dir.filePath(QStringLiteral("KasirStok.db")); }
    void closeDb();
    void reopenDb();

    qint64 number(const QString &sql) const; // kolom pertama dari baris pertama
    bool exec(const QString &sql) const;

    QTemporaryDir dir;
    FixedClock clock;
    std::unique_ptr<ks::Database> db;
};
