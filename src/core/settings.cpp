#include "core/settings.h"

using namespace Qt::StringLiterals;

namespace ks {

namespace {

QString yesNo(bool value)
{
    return value ? u"1"_s : u"0"_s;
}

QString assetName(AssetKey key)
{
    return key == AssetKey::Logo ? u"logo"_s : u"qris"_s;
}

} // namespace

QString Settings::raw(const QString &key) const
{
    Query q(m_db, u"SELECT value FROM settings WHERE key = ?"_s, {key});
    return q.next() ? q.text(0) : QString();
}

Result<void> Settings::setRaw(const QList<std::pair<QString, QString>> &values)
{
    Transaction transaction(m_db);
    for (const auto &[key, value] : values) {
        Query q(m_db, u"INSERT INTO settings(key, value) VALUES (?, ?)"
                      " ON CONFLICT(key) DO UPDATE SET value = excluded.value"_s,
                {key, value});
        if (!q.ok())
            return {ErrorCode::SaveFailed, {}, q.error()};
    }
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return {};
}

ShopInfo Settings::shop() const
{
    return {raw(u"shop.name"_s), raw(u"shop.address"_s), raw(u"shop.phone"_s), raw(u"shop.footer"_s)};
}

Result<void> Settings::setShop(const ShopInfo &value)
{
    return setRaw({{u"shop.name"_s, value.name},
                   {u"shop.address"_s, value.address},
                   {u"shop.phone"_s, value.phone},
                   {u"shop.footer"_s, value.footer}});
}

ReceiptSettings Settings::receipt() const
{
    ReceiptSettings value;
    value.printerName = raw(u"receipt.printer"_s);
    value.paperMm = raw(u"receipt.paper"_s) == "80"_L1 ? 80 : 58;
    value.autoPrint = raw(u"receipt.auto"_s) != "0"_L1;
    return value;
}

Result<void> Settings::setReceipt(const ReceiptSettings &value)
{
    return setRaw({{u"receipt.printer"_s, value.printerName},
                   {u"receipt.paper"_s, value.paperMm == 80 ? u"80"_s : u"58"_s},
                   {u"receipt.auto"_s, yesNo(value.autoPrint)}});
}

CashierSettings Settings::cashier() const
{
    CashierSettings value;
    const auto step = raw(u"cashier.step"_s);
    if (step == "0"_L1 || step == "500"_L1)
        value.weighStep = step.toLongLong();
    bool number = false;
    if (const auto limit = raw(u"cashier.limit"_s).toLongLong(&number); number && limit >= 0)
        value.discountLimit = limit;
    value.sound = raw(u"cashier.sound"_s) != "0"_L1;
    value.askOpening = raw(u"cashier.opening"_s) != "0"_L1;
    return value;
}

Result<void> Settings::setCashier(const CashierSettings &value)
{
    return setRaw({{u"cashier.step"_s, QString::number(value.weighStep)},
                   {u"cashier.limit"_s, QString::number(value.discountLimit)},
                   {u"cashier.sound"_s, yesNo(value.sound)},
                   {u"cashier.opening"_s, yesNo(value.askOpening)}});
}

BackupSettings Settings::backup() const
{
    return {raw(u"backup.folder"_s), raw(u"backup.serial"_s), raw(u"backup.relative"_s)};
}

Result<void> Settings::setBackup(const BackupSettings &value)
{
    return setRaw({{u"backup.folder"_s, value.extraFolder},
                   {u"backup.serial"_s, value.volumeSerial},
                   {u"backup.relative"_s, value.relativePath}});
}

QString Settings::language() const
{
    return raw(u"language"_s);
}

Result<void> Settings::setLanguage(const QString &code)
{
    return setRaw({{u"language"_s, code}});
}

QByteArray Settings::asset(AssetKey key) const
{
    Query q(m_db, u"SELECT data FROM assets WHERE key = ?"_s, {assetName(key)});
    return q.next() ? q.blob(0) : QByteArray();
}

Result<void> Settings::setAsset(AssetKey key, const QByteArray &png)
{
    const Query q = png.isEmpty() ? Query(m_db, u"DELETE FROM assets WHERE key = ?"_s, {assetName(key)})
                                  : Query(m_db, u"INSERT INTO assets(key, data) VALUES (?, ?)"
                                                " ON CONFLICT(key) DO UPDATE SET data = excluded.data"_s,
                                          {assetName(key), png});
    if (!q.ok())
        return {ErrorCode::SaveFailed, {}, q.error()};
    return {};
}

} // namespace ks
