#pragma once

#include "core/database.h"
#include "core/money.h"

namespace ks {

// Panjang isian paling banyak. Pengaturan awal dan Pengaturan memakai batas yang sama, supaya tidak ada yang terpotong.
namespace longest {
constexpr int kShopName = 40;
constexpr int kAddress = 80;
constexpr int kPhone = 30;
constexpr int kFooter = 80;
constexpr int kPerson = 30;
constexpr int kCustomer = 40;
}

struct ShopInfo
{
    QString name;
    QString address;
    QString phone;
    QString footer; // kalimat penutup struk
};

struct ReceiptSettings
{
    QString printerName;
    int paperMm = 58; // 58 atau 80
    bool autoPrint = true;
};

struct CashierSettings
{
    Rupiah weighStep = 100;      // pembulatan harga timbangan: 0, 100, atau 500
    Rupiah discountLimit = 5000; // di atas ini perlu PIN Pemilik
    bool sound = true;
};

struct BackupSettings
{
    QString extraFolder;  // folder tambahan, kosong kalau tidak dipakai
    QString volumeSerial; // nomor seri flashdisk, supaya tetap dikenali walau huruf drivenya berubah
    QString relativePath; // lokasi folder di dalam flashdisk
};

enum class AssetKey { Logo, Qris };

class Settings
{
public:
    explicit Settings(Database &db) : m_db(db) {}

    ShopInfo shop() const;
    Result<void> setShop(const ShopInfo &value);
    ReceiptSettings receipt() const;
    Result<void> setReceipt(const ReceiptSettings &value);
    CashierSettings cashier() const;
    Result<void> setCashier(const CashierSettings &value);
    BackupSettings backup() const;
    Result<void> setBackup(const BackupSettings &value);
    QString language() const; // "id", "en", atau kosong kalau belum dipilih
    Result<void> setLanguage(const QString &code);

    QByteArray asset(AssetKey key) const; // PNG, kosong kalau belum diisi
    Result<void> setAsset(AssetKey key, const QByteArray &png);

    QString raw(const QString &key) const;
    Result<void> setRaw(const QList<std::pair<QString, QString>> &values);

private:
    Database &m_db;
};

} // namespace ks
