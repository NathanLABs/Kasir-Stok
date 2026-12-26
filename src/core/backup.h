#pragma once

#include "core/clock.h"
#include "core/database.h"
#include "core/settings.h"
#include "core/volumes.h"

namespace ks {

struct BackupInfo
{
    QString path;
    QDateTime madeAt;
    int schemaVersion = 0;
    int itemCount = 0;
    std::optional<QDateTime> lastSale;
    qint64 history = 0;
    QString shopName;
};

struct BackupOutcome
{
    QString path;
    QString ownFolder;
    std::optional<Error> extraWarning;
};

// KasirStok_<tanggal>.db disimpan 30 terakhir, sisanya pengaman yang tidak pernah dihapus
class BackupService
{
public:
    static constexpr int kKeep = 30;

    BackupService(QString dataDir, const Clock &clock, const Volumes &volumes);

    QString databasePath() const;
    QString folder() const;

    BackupSettings target(const QString &chosenFolder) const;

    Result<BackupOutcome> runDaily(const BackupSettings &settings);
    Result<QString> backupTo(const QString &targetFolder);
    Result<QString> backupBeforeUpgrade(const QString &path, int fromVersion);
    Result<QString> backupBeforeImport();

    Result<BackupInfo> inspect(const QString &file) const;
    QList<BackupInfo> daily() const;
    std::optional<BackupInfo> latestHealthy() const;
    Result<void> setAsideDaily();

    // database harus sudah ditutup
    Result<void> restore(const QString &file);

    // panggil sebelum buka database
    bool recoverInterrupted() const;

private:
    Result<void> write(const QString &source, const QString &destination) const;
    bool keptHere(const QString &file, const QString &mine) const;
    std::optional<QString> placeFor(const QString &chosen, const QString &mine, const QString &today) const;
    QString freshPath(const QString &name) const;

    QString m_dataDir;
    const Clock &m_clock;
    const Volumes &m_volumes;
};

} // namespace ks
