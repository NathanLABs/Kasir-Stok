#include "core/database.h"

#include <QFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QUuid>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

// Pecah berkas SQL menjadi pernyataan. Isi pemicu (BEGIN ... END;) tidak dipotong.
QStringList statements(const QString &sql)
{
    QStringList list;
    QString current;
    for (QStringView line : QStringView(sql).split(u'\n')) {
        if (const auto comment = line.indexOf(u"--"); comment >= 0)
            line = line.first(comment);
        line = line.trimmed();
        if (line.isEmpty())
            continue;
        current += line;
        current += u' ';
        const bool trigger = current.startsWith("CREATE TRIGGER"_L1);
        if (line.endsWith(trigger ? "END;"_L1 : ";"_L1)) {
            list << current;
            current.clear();
        }
    }
    if (!current.isEmpty())
        list << current;
    return list;
}

ErrorCode classify(const QSqlError &error)
{
    constexpr int kCorrupt = 11;
    constexpr int kNotADatabase = 26;
    const int code = error.nativeErrorCode().toInt() & 0xff;
    return code == kCorrupt || code == kNotADatabase ? ErrorCode::DatabaseCorrupt : ErrorCode::DatabaseUnavailable;
}

} // namespace

QList<Migration> builtinMigrations()
{
    QFile file(u":/kscore/schema_v1.sql"_s);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("schema_v1.sql tidak ada di dalam program");
    return {Migration{1, QString::fromUtf8(file.readAll())}};
}

Database::Database(QString connection, QString path) : m_connection(std::move(connection)), m_path(std::move(path)) {}

Database::~Database()
{
    {
        auto connection = QSqlDatabase::database(m_connection, false);
        connection.close();
    }
    QSqlDatabase::removeDatabase(m_connection);
}

bool Database::run(const QString &sql) const
{
    QSqlQuery q(QSqlDatabase::database(m_connection, false));
    if (q.exec(sql))
        return true;
    m_lastError = q.lastError().text();
    return false;
}

Result<std::unique_ptr<Database>> Database::open(const QString &path, const BeforeMigrate &beforeMigrate,
                                                 const QList<Migration> &migrations)
{
    const QString name = u"kasirstok-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces);
    std::unique_ptr<Database> db(new Database(name, path));
    auto connection = QSqlDatabase::addDatabase(u"QSQLITE"_s, name);
    connection.setDatabaseName(path);
    connection.setConnectOptions(u"QSQLITE_BUSY_TIMEOUT=5000"_s);
    if (!connection.open())
        return {ErrorCode::DatabaseUnavailable, {}, connection.lastError().text()};

    // Kenali file-nya dulu. Sampai titik ini belum ada yang ditulis.
    const auto read = [&](const QString &sql, QVariant &value) -> std::optional<Error> {
        QSqlQuery q(connection);
        if (q.exec(sql) && q.next()) {
            value = q.value(0);
            return {};
        }
        return Error{classify(q.lastError()), {}, q.lastError().text()};
    };
    QVariant tables, applicationId, version;
    for (const auto &[sql, value] : {std::pair{u"SELECT count(*) FROM sqlite_master"_s, &tables},
                                     std::pair{u"PRAGMA application_id"_s, &applicationId},
                                     std::pair{u"PRAGMA user_version"_s, &version}}) {
        if (auto error = read(sql, *value))
            return *error;
    }
    const bool existing = tables.toInt() > 0;
    if (existing && applicationId.toInt() != kApplicationId)
        return ErrorCode::NotKasirStok;
    if (version.toInt() > migrations.last().version)
        return ErrorCode::DatabaseTooNew;
    if (existing) {
        QVariant health;
        if (auto error = read(u"PRAGMA quick_check(1)"_s, health))
            return Error{ErrorCode::DatabaseCorrupt, {}, error->detail};
        if (health.toString() != "ok"_L1)
            return {ErrorCode::DatabaseCorrupt, {}, health.toString()};
    }

    // WAL dengan synchronous FULL: transaksi yang sudah di-commit bertahan saat listrik mati.
    if (!db->run(u"PRAGMA journal_mode = WAL"_s) || !db->run(u"PRAGMA synchronous = FULL"_s)
        || !db->run(u"PRAGMA foreign_keys = ON"_s))
        return {ErrorCode::DatabaseUnavailable, {}, db->lastError()};

    const int from = version.toInt();
    if (existing && from < migrations.last().version && beforeMigrate) {
        if (auto saved = beforeMigrate(path, from); !saved.ok())
            return saved.error();
    }
    for (const auto &migration : migrations) {
        if (migration.version <= from)
            continue;
        Transaction transaction(*db);
        bool good = transaction.active();
        for (const auto &sql : statements(migration.sql))
            good = good && db->run(sql);
        good = good && db->run(u"PRAGMA user_version = "_s + QString::number(migration.version));
        if (!good || !transaction.commit())
            return {ErrorCode::SaveFailed, {}, db->lastError()};
    }
    return db;
}

Query::Query(const Database &db, const QString &sql, const QVariantList &values)
    : m_query(QSqlDatabase::database(db.m_connection, false))
{
    m_query.setForwardOnly(true);
    m_ok = m_query.prepare(sql);
    if (m_ok) {
        for (const auto &value : values) {
            // Qt menyimpan QString() sebagai NULL. NULL yang disengaja ditulis dengan orNull() atau QVariant kosong.
            const bool empty = !value.isNull() && value.typeId() == QMetaType::QString && value.toString().isNull();
            m_query.addBindValue(empty ? QVariant(u""_s) : value);
        }
        m_ok = m_query.exec();
    }
    if (!m_ok)
        db.m_lastError = error();
}

QString Query::error() const
{
    return m_query.lastError().text();
}

std::optional<qint64> Query::maybe(int column) const
{
    if (isNull(column))
        return {};
    return i64(column);
}

QVariant orNull(const std::optional<qint64> &value)
{
    return value ? QVariant(*value) : QVariant(QMetaType(QMetaType::LongLong));
}

Transaction::Transaction(Database &db) : m_db(db)
{
    if (m_db.m_depth == 0) {
        if (!m_db.run(u"BEGIN IMMEDIATE"_s))
            return;
        m_db.m_doomed = false;
    }
    ++m_db.m_depth;
    m_active = true;
}

Transaction::~Transaction()
{
    if (!m_active)
        return;
    m_db.m_doomed = true;
    if (--m_db.m_depth == 0)
        m_db.run(u"ROLLBACK"_s);
}

bool Transaction::commit()
{
    if (!m_active)
        return false;
    m_active = false;
    if (--m_db.m_depth > 0)
        return !m_db.m_doomed;
    if (!m_db.m_doomed && m_db.run(u"COMMIT"_s))
        return true;
    m_db.run(u"ROLLBACK"_s);
    return false;
}

} // namespace ks
