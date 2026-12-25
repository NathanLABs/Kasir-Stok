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

// Jam yang bisa diatur tes. Awalnya 23 Desember 2026 pukul 07.00 waktu komputer.
class FixedClock : public ks::Clock
{
public:
    QDateTime t{QDate(2026, 12, 23), QTime(7, 0)};
    QDateTime now() const override { return t; }
};

QDateTime at(const char *iso); // "2026-12-23T23:59:50" menurut waktu komputer

// Untuk main() tes yang dibagi: "bagian:2/4" menjalankan fungsi ke-2, 6, 10, dan seterusnya. Fungsi baru otomatis
// kebagian, jadi tidak ada yang terlewat.
int runPart(QObject *test, int argc, char **argv);

// 24 barang dari mockup, lengkap dengan kategori, satuan, harga, pengingat, stok, dan modalnya.
// 10.000 barang dan 100.000 transaksi selama setahun, untuk mengukur kecepatan.
void fillBigShop(ks::Database &db, qint64 cashierId);

QHash<QString, qint64> seedMockItems(ks::CatalogService &catalog, ks::StockService &stock, const ks::Actor &owner);
QStringList defaultCategories();

// Toko yang dibuat Kasir Stok 0.1.0 yang asli, belum pernah dibuka versi ini: satu hari jualan (lima transaksi, 0003
// dibatalkan), satu keranjang ditahan, Bu Siti (PIN 1234) dan Rina (PIN 5678).
struct OldShop
{
    OldShop();
    static QString script(); // isi tests/data/toko-0.1.sql

    QTemporaryDir dir;
    QString path; // KasirStok.db di dalam dir
};

// "mi" untuk satuan dasar, "mi/dus" untuk kemasan.
ks::Cart cartOf(const ks::CatalogService &catalog, const QHash<QString, qint64> &ids,
                std::initializer_list<std::pair<const char *, ks::Milli>> lines);

// Hasil "Satu hari contoh": omzet 562.000, laba 61.950, laci 479.000, sisa kasbon Bu Ani 35.000. Barangnya harus sudah ada,
// kasirnya belum dibuka. Tanpa returnya, omzetnya 578.000.
struct SampleDay
{
    enum Part { Full, WithoutReturn };

    qint64 ani = 0;
    qint64 qris = 0;   // 0002, 34.000
    qint64 dus = 0;    // 0005, satu dus mi goreng 128.000
    qint64 credit = 0; // 0006, 97.000 dengan uang muka 37.000
};
struct DayServices // dari Shop atau AppContext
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

// Database kosong di folder sementara. Tidak pernah menyentuh data asli.
struct TestShop
{
    TestShop();
    virtual ~TestShop();

    QString path() const { return dir.filePath(QStringLiteral("KasirStok.db")); }
    virtual void closeDb();
    virtual void reopenDb();

    qint64 number(const QString &sql) const; // kolom pertama dari baris pertama
    bool exec(const QString &sql) const;

    QTemporaryDir dir;
    FixedClock clock;
    std::unique_ptr<ks::Database> db;
};

// Toko yang sudah berisi Pemilik "Bu Siti" (PIN 1234) dan Kasir "Rina" (PIN 5678).
struct Shop : TestShop
{
    Shop();

    void closeDb() override;
    void reopenDb() override;

    ks::Actor owner() const { return {ownerId}; }
    ks::Actor cashier() const { return {cashierId}; }
    ks::Actor approvedByOwner() const { return {cashierId, ownerId}; } // Rina melakukan, Bu Siti mengizinkan

    // Barang satu satuan dengan harga, dan kalau perlu barcode.
    qint64 addItem(const QString &name, ks::Rupiah price, const QString &barcode = {},
                   ks::SellKind kind = ks::SellKind::Count, const QString &unit = QStringLiteral("pcs"));
    qint64 category(const QString &name) const;

    void seedMockItems() { ids = ::seedMockItems(*catalog, *stock, owner()); }
    qint64 id(const char *key) const { return ids.value(QString::fromLatin1(key)); }
    qint64 unit(const char *key, const QString &name = {}) const; // kosong: satuan dasar
    ks::StockState state(const char *key) const;
    QHash<QString, ks::StockState> allStates() const;

    // Keranjang dengan satuan dasar, atau "mi/dus" untuk kemasan.
    ks::Cart cart(std::initializer_list<std::pair<const char *, ks::Milli>> lines) const;
    ks::Cart mockCart() const; // keranjang di mockup: 7 barang, diskon 2.000, total 125.000
    // Jual dengan uang pas, atau lewat cara bayar lain. Gagal menghentikan tes.
    ks::SaleResult sell(const ks::Cart &cart, ks::PayMethod method = ks::PayMethod::Cash, ks::Rupiah tendered = 0);

    SampleDay sampleDay(SampleDay::Part part = SampleDay::Full); // sekalian mengisi barangnya
    void returnFrom(qint64 saleId, const char *key, ks::Milli baseQty); // kembali tunai, diizinkan Pemilik
    void adopt(const OldShop &old); // lanjutkan data versi 0.1 dengan versi ini

    // Kosong kalau semua angka di database saling cocok; kalau tidak, berisi yang salah.
    QString verifyAll() const;
    // Penjualan dan pembatalan sebelum ini dibuat versi 0.1, yang belum mencatat uang laci.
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

// Toko dengan kasir yang sudah dibuka (modal awal 0) dan satu pelanggan.
struct CreditShop : Shop
{
    CreditShop();

    ks::Cart groceries() const { return cart({{"beras", 5000}, {"minyak", 1000}}); } // 97.000
    ks::Cart worth(ks::Rupiah total) const;                                          // beras kiloan seharga total
    ks::SaleResult sellOnCredit(const ks::Cart &cart, qint64 customerId, ks::Rupiah down = 0);
    // Batalkan dan kembalikan rinciannya, yang harus sama dengan pratinjaunya.
    ks::Refund voidAll(const ks::SaleResult &sale);

    qint64 shiftId = 0;
    qint64 ani = 0;
};
