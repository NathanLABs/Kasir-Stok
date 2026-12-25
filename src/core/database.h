#pragma once

#include "core/result.h"

#include <QList>
#include <QSqlQuery>
#include <QString>
#include <QVariant>

#include <functional>
#include <memory>

namespace ks {

struct Migration
{
    int version;
    QString sql; // satu pernyataan boleh beberapa baris, tetapi satu baris hanya satu pernyataan
};

QList<Migration> builtinMigrations();

// Dipanggil sekali sebelum database lama diubah, dengan lokasi dan versi lamanya.
using BeforeMigrate = std::function<Result<void>(const QString &path, int fromVersion)>;

struct DatabaseInfo
{
    int version = 0;
    int itemCount = 0;
    bool hasOwner = false; // salah: toko kosong yang pengaturan awalnya belum selesai
    std::optional<qint64> lastSaleAt;
    std::optional<qint64> madeAt; // hanya ada di file cadangan
    qint64 history = 0;           // bertambah setiap kali datanya berubah; untuk membandingkan dua cadangan
    QString shopName;
};

// Satu sambungan ke database toko. Dipakai dari satu utas saja.
class Database
{
public:
    static constexpr int kApplicationId = 0x4B535431; // "KST1"

    static Result<std::unique_ptr<Database>> open(const QString &path, const BeforeMigrate &beforeMigrate = {},
                                                  const QList<Migration> &migrations = builtinMigrations());
    ~Database();

    // Periksa seluruh isi file tanpa mengubahnya.
    static Result<DatabaseInfo> probe(const QString &path);
    // Selesaikan penulisan yang terputus listrik (-journal yang tertinggal) di file milik sendiri. Sebelum itu, probe()
    // yang hanya membaca akan ditolak.
    static void settle(const QString &path);
    // Seperti DatabaseInfo::history, tanpa memeriksa isi filenya, jadi cepat. Kosong kalau tidak bisa dibaca.
    static std::optional<qint64> history(const QString &path);
    // Benar kalau newer adalah lanjutan dari older: barang, perubahan stok, uang laci, dan kasbon terakhir di older ada
    // juga di sana.
    static bool continues(const QString &older, const QString &newer);

    // Salinan utuh ke file baru, walau database sedang dipakai sambungan lain atau belum sempat ditutup. Tanpa keepSource,
    // -wal yang tertinggal sekalian digabung ke sumbernya; dengan keepSource, sumbernya hanya dibaca.
    static Result<void> snapshot(const QString &from, const QString &to, qint64 madeAt, bool keepSource = false);

    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    QString path() const { return m_path; }
    qint64 changeCount() const; // baris yang sudah diubah lewat sambungan ini

private:
    friend class Query;
    friend class Transaction;

    Database(QString connection, QString path);
    bool run(const QString &sql) const; // pernyataan tetap tanpa nilai: PRAGMA, BEGIN, dan isi migrasi
    QString lastError() const { return m_lastError; }

    QString m_connection;
    QString m_path;
    mutable QString m_lastError;
    int m_depth = 0;       // transaksi bersarang
    bool m_doomed = false; // ada bagian yang tidak di-commit
    int m_refused = 0;     // transaksi yang tidak bisa dimulai dan belum selesai cakupannya
};

// Menjalankan satu pernyataan SQL. Nilai selalu lewat parameter, tidak pernah dirangkai ke dalam SQL.
class Query
{
public:
    Query(const Database &db, const QString &sql, const QVariantList &values = {});

    bool ok() const { return m_ok; }
    bool next() { return m_ok && m_query.next(); }
    qint64 i64(int column) const { return m_query.value(column).toLongLong(); }
    int i32(int column) const { return m_query.value(column).toInt(); }
    bool flag(int column) const { return i32(column) != 0; }
    QString text(int column) const { return m_query.value(column).toString(); }
    QByteArray blob(int column) const { return m_query.value(column).toByteArray(); }
    bool isNull(int column) const { return m_query.isNull(column); }
    std::optional<qint64> maybe(int column) const;

    qint64 lastId() const { return m_query.lastInsertId().toLongLong(); }
    int changed() const { return m_query.numRowsAffected(); }
    QString error() const;

private:
    QSqlQuery m_query;
    bool m_ok = false;
};

QVariant orNull(const std::optional<qint64> &value); // untuk kolom yang boleh kosong

// Berhasil semua atau batal semua. Tanpa commit(), semuanya dibatalkan. Boleh bersarang:
// kalau satu bagian di dalam tidak di-commit, seluruhnya batal. Kalau transaksinya tidak bisa dimulai, semua Query
// di dalam cakupannya ditolak, supaya tidak ada yang tersimpan satu per satu.
class [[nodiscard]] Transaction
{
public:
    explicit Transaction(Database &db);
    ~Transaction();
    Transaction(const Transaction &) = delete;
    Transaction &operator=(const Transaction &) = delete;

    bool active() const { return m_active; }
    bool commit();

private:
    Database &m_db;
    bool m_active = false;
    bool m_refused = false;
};

} // namespace ks
