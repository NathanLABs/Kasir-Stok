#pragma once

#include "app/receipt/receiptprinter.h"
#include "core/auth.h"
#include "core/backup.h"
#include "core/catalog.h"
#include "core/customers.h"
#include "core/drafts.h"
#include "core/reports.h"
#include "core/returns.h"
#include "core/sales.h"
#include "core/settings.h"
#include "core/shifts.h"
#include "core/stock.h"

namespace ks {

class BackupScheduler;

// Isian pengaturan awal.
struct NewShop
{
    ShopInfo info;
    QByteArray logo;
    QByteArray qris;
    QString ownerName;
    QString ownerPin;
    QString recoveryCode;
    QString cashierName; // kosong: belum ada kasir
    QString cashierPin;
    ReceiptSettings receipt;
    QString language;
    QStringList categories;
};

// Semua layanan untuk satu toko yang sedang terbuka.
class AppContext
{
public:
    ~AppContext();
    static QString defaultDataDir(); // %LOCALAPPDATA%\KasirStok, atau KASIRSTOK_DATA_DIR

    static Result<std::unique_ptr<AppContext>> open(const QString &dataDir, std::unique_ptr<Clock> clock = nullptr,
                                                    int pinRounds = 600'000);

    // Simpan semua isian pengaturan awal sekaligus, atau tidak sama sekali. Mengembalikan Pemiliknya.
    Result<User> createShop(const NewShop &shop);

    // Ganti seluruh data dengan isi cadangan. Kalau berhasil, semua orang harus masuk lagi memakai PIN
    // di cadangan itu; kalau gagal, data semula tetap terbuka.
    Result<void> restore(const QString &file);

    // Salah kalau datanya tidak bisa dibuka lagi setelah pemulihan gagal. Aplikasinya harus ditutup.
    bool isOpen() const { return m_db != nullptr; }

    const QString &dataDir() const { return m_dataDir; }
    const Clock &clock() const { return *m_clock; }
    Database &db() { return *m_db; }
    Settings &settings() { return *m_settings; }
    AuthService &auth() { return *m_auth; }
    CatalogService &catalog() { return *m_catalog; }
    StockService &stock() { return *m_stock; }
    SaleService &sales() { return *m_sales; }
    DraftService &drafts() { return *m_drafts; }
    ShiftService &shifts() { return *m_shifts; }
    CustomerService &customers() { return *m_customers; }
    ReturnService &returns() { return *m_returns; }
    ReportService &reports() { return *m_reports; }
    BackupService &backup() { return *m_backup; }
    ReceiptPrinter &printer() { return m_printer; }
    BackupScheduler &scheduler() { return *m_scheduler; }

    std::optional<User> user; // yang sedang masuk
    Actor actor(std::optional<qint64> approvedBy = {}) const { return {user ? user->id : 0, approvedBy}; }
    bool isOwner() const { return user && user->role == Role::Owner; }

private:
    AppContext();
    Result<void> openServices();
    void closeServices();

    QString m_dataDir;
    int m_pinRounds = 0;
    Volumes m_volumes;
    std::unique_ptr<Clock> m_clock;
    std::unique_ptr<BackupService> m_backup;
    std::unique_ptr<Database> m_db;
    std::unique_ptr<Settings> m_settings;
    std::unique_ptr<AuthService> m_auth;
    std::unique_ptr<CatalogService> m_catalog;
    std::unique_ptr<StockService> m_stock;
    std::unique_ptr<SaleService> m_sales;
    std::unique_ptr<DraftService> m_drafts;
    std::unique_ptr<ShiftService> m_shifts;
    std::unique_ptr<CustomerService> m_customers;
    std::unique_ptr<ReturnService> m_returns;
    std::unique_ptr<ReportService> m_reports;
    ReceiptPrinter m_printer;
    std::unique_ptr<BackupScheduler> m_scheduler; // selesai lebih dulu dari yang lain
};

} // namespace ks
