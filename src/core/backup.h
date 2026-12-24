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
    qint64 history = 0; // lihat DatabaseInfo
    QString shopName;
};

struct BackupOutcome
{
    QString path;                      // cadangan di komputer ini
    QString ownFolder;                 // subfolder khusus toko ini, kalau folder tambahannya berisi cadangan lain
    std::optional<Error> extraWarning; // folder tambahan atau flashdisk bermasalah
};

// Cadangan dan pemulihan. Memakai sambungan database sendiri, jadi aman dijalankan di utas lain.
//   KasirStok.db                                   data toko
//   cadangan/KasirStok_2026-12-23.db               harian, 30 terakhir
//   cadangan/sebelum-pulih_..., rusak_...          pengaman saat memulihkan, tidak pernah dihapus aplikasi
//   cadangan/toko-lama_2026-12-23.db               harian dari toko sebelumnya, tidak pernah dihapus aplikasi
//   cadangan/sebelum-pembaruan_v1_2026-12-23.db    sebelum susunan database berubah
class BackupService
{
public:
    static constexpr int kKeep = 30;

    BackupService(QString dataDir, const Clock &clock, const Volumes &volumes);

    QString databasePath() const;
    QString folder() const;

    // Folder tambahan pilihan Pemilik, beserta nomor seri diskanya.
    BackupSettings target(const QString &chosenFolder) const;

    Result<BackupOutcome> runDaily(const BackupSettings &settings);
    Result<QString> backupTo(const QString &targetFolder); // cadangan manual
    Result<QString> backupBeforeUpgrade(const QString &path, int fromVersion);

    Result<BackupInfo> inspect(const QString &file) const; // memeriksa seluruh isi file tanpa mengubahnya
    QList<BackupInfo> daily() const;                       // terbaru dulu; hanya path dan madeAt
    // Cadangan harian terbaru yang utuh. Kalau tanggalnya tidak bisa dipercaya, yang isinya paling lengkap.
    std::optional<BackupInfo> latestHealthy() const;
    // Beri nama lain untuk semua cadangan harian, supaya toko baru di komputer yang sama tidak menimpanya.
    Result<void> setAsideDaily();

    // Database harus sudah ditutup. Data sekarang dicadangkan dulu, dan kembali kalau pemulihan gagal.
    Result<void> restore(const QString &file);

    // Bereskan pemulihan yang terputus, misalnya karena mati lampu. Dipanggil sebelum membuka database. Salah: filenya
    // masih dipegang program lain, jadi database belum boleh dibuka, karena yang terbuka bisa toko kosong atau data lama.
    bool recoverInterrupted() const;

private:
    Result<void> write(const QString &source, const QString &destination) const;
    // Flashdisk bisa dipakai bergantian oleh toko atau komputer lain. Cadangan di sana hanya boleh ditimpa atau dihapus
    // kalau isinya sudah ada di komputer ini: di cadangan terbaru (mine), atau di pengaman sebelum pemulihan.
    bool keptHere(const QString &file, const QString &mine) const;
    // Yang dipilih, atau subfoldernya. Kosong: file terakhir di sana sedang dipegang, jadi belum diketahui punya siapa.
    std::optional<QString> placeFor(const QString &chosen, const QString &mine, const QString &today) const;
    QString freshPath(const QString &name) const;

    QString m_dataDir;
    const Clock &m_clock;
    const Volumes &m_volumes;
};

} // namespace ks
