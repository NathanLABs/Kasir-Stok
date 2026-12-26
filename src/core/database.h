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
    QString sql; // satu baris hanya boleh satu pernyataan
};

QList<Migration> builtinMigrations();

using BeforeMigrate = std::function<Result<void>(const QString &path, int fromVersion)>;

struct DatabaseInfo
{
    int version = 0;
    int itemCount = 0;
    bool hasOwner = false;
    std::optional<qint64> lastSaleAt;
    std::optional<qint64> madeAt;
    qint64 history = 0;
    QString shopName;
};

// pakai dari satu thread saja
class Database
{
public:
    static constexpr int kApplicationId = 0x4B535431; // "KST1"

    static Result<std::unique_ptr<Database>> open(const QString &path, const BeforeMigrate &beforeMigrate = {},
                                                  const QList<Migration> &migrations = builtinMigrations());
    ~Database();

    static Result<DatabaseInfo> probe(const QString &path);
    static void settle(const QString &path);
    static std::optional<qint64> history(const QString &path);
    static bool continues(const QString &older, const QString &newer);

    static Result<void> snapshot(const QString &from, const QString &to, qint64 madeAt, bool keepSource = false);

    Database(const Database &) = delete;
    Database &operator=(const Database &) = delete;

    QString path() const { return m_path; }
    qint64 changeCount() const;

private:
    friend class Query;
    friend class Transaction;

    Database(QString connection, QString path);
    bool run(const QString &sql) const;
    QString lastError() const { return m_lastError; }

    QString m_connection;
    QString m_path;
    mutable QString m_lastError;
    int m_depth = 0;
    bool m_doomed = false;
    int m_refused = 0;
};

// nilai selalu lewat parameter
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

QVariant orNull(const std::optional<qint64> &value);

// tanpa commit() semuanya batal, boleh bersarang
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
