#pragma once

#include "core/auth.h"
#include "core/catalog.h"
#include "core/clock.h"
#include "core/costing.h"
#include "core/customers.h"
#include "core/database.h"
#include "core/drafts.h"
#include "core/reports.h"
#include "core/returns.h"
#include "core/sales.h"
#include "core/settings.h"
#include "core/shifts.h"
#include "core/stock.h"

#include <QDateTime>
#include <QHash>
#include <QString>
#include <QTemporaryDir>

#include <memory>

class FixedClock : public ks::Clock
{
public:
    QDateTime t{QDate(2026, 12, 23), QTime(7, 0)};
    QDateTime now() const override { return t; }
};

QDateTime at(const char *iso);

// bagian:2/4 = fungsi ke-2, 6, 10, ...
int runPart(QObject *test, int argc, char **argv);

void fillBigShop(ks::Database &db, qint64 cashierId);

QHash<QString, qint64> seedMockItems(ks::CatalogService &catalog, ks::StockService &stock, const ks::Actor &owner);
QStringList defaultCategories();

// dibuat pakai 0.1.0 yang asli
struct OldShop
{
    OldShop();
    static QString script();

    QTemporaryDir dir;
    QString path;
};

ks::Cart cartOf(const ks::CatalogService &catalog, const QHash<QString, qint64> &ids,
                std::initializer_list<std::pair<const char *, ks::Milli>> lines);

// omzet 562.000, laba 61.950, laci 479.000, sisa kasbon 35.000
struct SampleDay
{
    enum Part { Full, WithoutReturn };

    qint64 ani = 0;
    qint64 qris = 0;
    qint64 dus = 0;
    qint64 credit = 0;
};
struct DayServices
{
    FixedClock &clock;
    ks::CatalogService &catalog;
    ks::StockService &stock;
    ks::SaleService &sales;
    ks::ShiftService &shifts;
    ks::CustomerService &customers;
    ks::ReturnService &returns;
    const QHash<QString, qint64> &ids;
    ks::Actor owner;
    ks::Actor cashier;
};
SampleDay playSampleDay(const DayServices &on, SampleDay::Part part = SampleDay::Full);

struct TestShop
{
    TestShop();
    virtual ~TestShop();

    QString path() const { return dir.filePath(QStringLiteral("KasirStok.db")); }
    virtual void closeDb();
    virtual void reopenDb();

    qint64 number(const QString &sql) const;
    bool exec(const QString &sql) const;

    QTemporaryDir dir;
    FixedClock clock;
    std::unique_ptr<ks::Database> db;
};

// Bu Siti (PIN 1234) dan Rina (PIN 5678)
struct Shop : TestShop
{
    Shop();

    void closeDb() override;
    void reopenDb() override;

    ks::Actor owner() const { return {ownerId}; }
    ks::Actor cashier() const { return {cashierId}; }
    ks::Actor approvedByOwner() const { return {cashierId, ownerId}; }

    qint64 addItem(const QString &name, ks::Rupiah price, const QString &barcode = {},
                   ks::SellKind kind = ks::SellKind::Count, const QString &unit = QStringLiteral("pcs"));
    qint64 category(const QString &name) const;

    void seedMockItems() { ids = ::seedMockItems(*catalog, *stock, owner()); }
    qint64 id(const char *key) const { return ids.value(QString::fromLatin1(key)); }
    qint64 unit(const char *key, const QString &name = {}) const;
    ks::StockState state(const char *key) const;
    QHash<QString, ks::StockState> allStates() const;

    ks::Cart cart(std::initializer_list<std::pair<const char *, ks::Milli>> lines) const;
    ks::Cart mockCart() const;
    ks::SaleResult sell(const ks::Cart &cart, ks::PayMethod method = ks::PayMethod::Cash, ks::Rupiah tendered = 0);

    SampleDay sampleDay(SampleDay::Part part = SampleDay::Full);
    void returnFrom(qint64 saleId, const char *key, ks::Milli baseQty);
    void adopt(const OldShop &old);

    // kosong = semua angka cocok
    QString verifyAll() const;
    qint64 firstSaleWithCash = 1;
    qint64 upgradedAt = 0;

    std::unique_ptr<ks::AuthService> auth;
    std::unique_ptr<ks::CatalogService> catalog;
    std::unique_ptr<ks::StockService> stock;
    std::unique_ptr<ks::Settings> settings;
    std::unique_ptr<ks::SaleService> sales;
    std::unique_ptr<ks::DraftService> drafts;
    std::unique_ptr<ks::ShiftService> shifts;
    std::unique_ptr<ks::CustomerService> customers;
    std::unique_ptr<ks::ReturnService> returns;
    std::unique_ptr<ks::ReportService> reports;
    QHash<QString, qint64> ids;
    qint64 ownerId = 0;
    qint64 cashierId = 0;
    QString recoveryCode;
};

struct CreditShop : Shop
{
    CreditShop();

    ks::Cart groceries() const { return cart({{"beras", 5000}, {"minyak", 1000}}); }
    ks::Cart worth(ks::Rupiah total) const;
    ks::SaleResult sellOnCredit(const ks::Cart &cart, qint64 customerId, ks::Rupiah down = 0);
    ks::Refund voidAll(const ks::SaleResult &sale);

    qint64 shiftId = 0;
    qint64 ani = 0;
};
