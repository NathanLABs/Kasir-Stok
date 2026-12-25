#pragma once

#include "core/database.h"
#include "core/money.h"

namespace ks {

namespace longest {
constexpr int kShopName = 40;
constexpr int kAddress = 80;
constexpr int kPhone = 30;
constexpr int kFooter = 80;
constexpr int kPerson = 30;
constexpr int kCustomer = 40;
constexpr int kItemName = 80;
constexpr int kUnitName = 20;
constexpr int kBarcode = 48;
constexpr int kCategory = 30;
}

struct ShopInfo
{
    QString name;
    QString address;
    QString phone;
    QString footer;
};

struct ReceiptSettings
{
    QString printerName;
    int paperMm = 58;
    bool autoPrint = true;
};

struct CashierSettings
{
    Rupiah weighStep = 100;
    Rupiah discountLimit = 5000;
    bool sound = true;
    bool askOpening = true;
};

struct BackupSettings
{
    QString extraFolder;
    QString volumeSerial; // huruf drive flashdisk bisa berubah
    QString relativePath;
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
    QString language() const;
    Result<void> setLanguage(const QString &code);

    QByteArray asset(AssetKey key) const;
    Result<void> setAsset(AssetKey key, const QByteArray &png);

    QString raw(const QString &key) const;
    Result<void> setRaw(const QList<std::pair<QString, QString>> &values);

private:
    Database &m_db;
};

} // namespace ks
