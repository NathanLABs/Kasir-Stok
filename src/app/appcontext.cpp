#include "app/appcontext.h"

#include <QDir>
#include <QStandardPaths>

using namespace Qt::StringLiterals;

namespace ks {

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
    c->m_clock = clock ? std::move(clock) : std::make_unique<Clock>();
    c->m_backup = std::make_unique<BackupService>(dataDir, *c->m_clock, c->m_volumes);
    QDir().mkpath(dataDir);
    BackupService::recoverInterrupted(dataDir);

    auto db = Database::open(c->m_backup->databasePath(), [&](const QString &path, int from) -> Result<void> {
        const auto saved = c->m_backup->backupBeforeUpgrade(path, from);
        return saved.ok() ? Result<void>() : saved.error();
    });
    if (!db.ok())
        return db.error();
    c->m_db = db.take();
    c->m_settings = std::make_unique<Settings>(*c->m_db);
    c->m_auth = std::make_unique<AuthService>(*c->m_db, *c->m_clock, pinRounds);
    c->m_catalog = std::make_unique<CatalogService>(*c->m_db, *c->m_clock, *c->m_auth);
    c->m_stock = std::make_unique<StockService>(*c->m_db, *c->m_clock, *c->m_auth);
    c->m_sales = std::make_unique<SaleService>(*c->m_db, *c->m_clock, *c->m_auth, *c->m_settings);
    c->m_drafts = std::make_unique<DraftService>(*c->m_db, *c->m_clock);
    return c;
}

} // namespace ks
