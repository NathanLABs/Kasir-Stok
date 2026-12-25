#include "app/appcontext.h"

#include "app/backupscheduler.h"

#include <QDir>
#include <QFile>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace ks {

AppContext::AppContext() = default;

AppContext::~AppContext() = default;

QString AppContext::defaultDataDir()
{
    const auto chosen = qEnvironmentVariable("KASIRSTOK_DATA_DIR");
    if (!chosen.isEmpty())
        return QDir::cleanPath(QDir::fromNativeSeparators(chosen));
    return QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + u"/KasirStok"_s;
}

Result<std::unique_ptr<AppContext>> AppContext::open(const QString &dataDir, std::unique_ptr<Clock> clock, int pinRounds)
{
    std::unique_ptr<AppContext> c(new AppContext);
    c->m_dataDir = dataDir;
    c->m_pinRounds = pinRounds;
    c->m_clock = clock ? std::move(clock) : std::make_unique<Clock>();
    c->m_backup = std::make_unique<BackupService>(dataDir, *c->m_clock, c->m_volumes);
    QDir().mkpath(dataDir);
    if (!c->m_backup->recoverInterrupted())
        return {ErrorCode::DatabaseUnavailable, {}, u"data aslinya di .lama masih dipegang program lain"_s};

    if (auto opened = c->openServices(); !opened.ok())
        return opened.error();
    c->m_scheduler = std::make_unique<BackupScheduler>(*c);
    return c;
}

Result<void> AppContext::openServices()
{
    auto db = Database::open(m_backup->databasePath(), [this](const QString &path, int from) -> Result<void> {
        const auto saved = m_backup->backupBeforeUpgrade(path, from);
        return saved.ok() ? Result<void>() : saved.error();
    });
    if (!db.ok())
        return db.error();
    m_db = db.take();
    Query(*m_db, u"DELETE FROM settings WHERE key = 'backup.made'"_s); // yang sudah dipakai berjualan bukan cadangan lagi
    m_settings = std::make_unique<Settings>(*m_db);
    m_auth = std::make_unique<AuthService>(*m_db, *m_clock, m_pinRounds);
    m_catalog = std::make_unique<CatalogService>(*m_db, *m_clock, *m_auth);
    m_stock = std::make_unique<StockService>(*m_db, *m_clock, *m_auth);
    m_sales = std::make_unique<SaleService>(*m_db, *m_clock, *m_auth, *m_settings);
    m_drafts = std::make_unique<DraftService>(*m_db, *m_clock);
    m_shifts = std::make_unique<ShiftService>(*m_db, *m_clock);
    m_customers = std::make_unique<CustomerService>(*m_db, *m_clock, *m_auth);
    m_returns = std::make_unique<ReturnService>(*m_db, *m_clock, *m_auth);
    m_reports = std::make_unique<ReportService>(*m_db);
    return {};
}

void AppContext::closeServices()
{
    m_reports.reset();
    m_returns.reset();
    m_customers.reset();
    m_shifts.reset();
    m_drafts.reset();
    m_sales.reset();
    m_stock.reset();
    m_catalog.reset();
    m_auth.reset();
    m_settings.reset();
    m_db.reset();
}

Result<User> AppContext::createShop(const NewShop &shop)
{
    Transaction transaction(*m_db);
    const auto code = m_auth->createOwner(shop.ownerName, shop.ownerPin, shop.recoveryCode);
    if (!code.ok())
        return code.error();
    const auto owner = m_auth->users().last();
    if (!shop.cashierName.simplified().isEmpty()) {
        const auto cashier = m_auth->addCashier(shop.cashierName, shop.cashierPin, {owner.id});
        if (!cashier.ok())
            return cashier.error();
    }
    m_catalog->seedCategories(shop.categories);
    for (const auto &saved : {m_settings->setShop(shop.info), m_settings->setReceipt(shop.receipt), m_settings->setLanguage(shop.language),
                              m_settings->setAsset(AssetKey::Logo, shop.logo), m_settings->setAsset(AssetKey::Qris, shop.qris)}) {
        if (!saved.ok())
            return saved.error();
    }
    if (!transaction.commit())
        return ErrorCode::SaveFailed;
    return owner;
}

Result<void> AppContext::restore(const QString &file)
{
    if (const auto usable = m_backup->inspect(file); !usable.ok())
        return usable.error();
    m_scheduler->waitIdle(); // file yang sedang dicadangkan tidak bisa diganti
    closeServices();
    auto restored = m_backup->restore(file);
    // Kalau file barunya dipegang program lain, pemulihan yang gagal bisa meninggalkannya terpasang. Data semula harus
    // kembali dulu; selama belum bisa, tidak ada yang dibuka. Tanpa filenya, membuka berarti membuat toko kosong.
    const bool present = (restored.ok() || m_backup->recoverInterrupted()) && QFile::exists(m_backup->databasePath());
    if (const auto opened = present ? openServices() : Result<void>(ErrorCode::DatabaseUnavailable); !opened.ok()) {
        user.reset();
        return opened;
    }
    m_scheduler->databaseReopened();
    if (restored.ok()) {
        user.reset();
        m_scheduler->run(); // cadangan hari ini masih berisi data yang baru saja diganti
    }
    return restored;
}

} // namespace ks
