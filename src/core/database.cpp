#include "core/database.h"

#include <QFile>
#include <QSqlDatabase>
#include <QSqlError>
#include <QThread>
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

constexpr int kReadOnlyFile = 8;
constexpr int kNotADatabase = 26;
constexpr int kWriteWaitMs = 3000; // selama ini program lain boleh memegang file yang baru akan dibuka

const auto kReadOnly = u"QSQLITE_OPEN_READONLY;QSQLITE_BUSY_TIMEOUT=5000"_s;

// Lihat DatabaseInfo::history. File versi 1 belum punya buku laci dan kasbon.
QString historySql(int version)
{
    return version < 2 ? u"SELECT (SELECT ifnull(max(id), 0) FROM stock_moves) + (SELECT ifnull(max(id), 0) FROM audit_log)"
                          " + (SELECT ifnull(max(id), 0) FROM items)"_s
                       : u"SELECT (SELECT ifnull(max(id), 0) FROM stock_moves) + (SELECT ifnull(max(id), 0) FROM audit_log)"
                          " + (SELECT ifnull(max(id), 0) FROM items) + (SELECT ifnull(max(id), 0) FROM cash_moves)"
                          " + (SELECT ifnull(max(id), 0) FROM debt_entries)"_s;
}

ErrorCode classify(const QSqlError &error)
{
    constexpr int kCorrupt = 11;
    const int code = error.nativeErrorCode().toInt() & 0xff;
    return code == kCorrupt || code == kNotADatabase ? ErrorCode::DatabaseCorrupt : ErrorCode::DatabaseUnavailable;
}

// Sambungan sementara yang selalu dibereskan.
class RawConnection
{
public:
    RawConnection(const QString &path, const QString &options)
        : m_name(u"sementara-"_s + QUuid::createUuid().toString(QUuid::WithoutBraces))
    {
        auto connection = QSqlDatabase::addDatabase(u"QSQLITE"_s, m_name);
        connection.setDatabaseName(path);
        connection.setConnectOptions(options);
        if (!connection.open())
            m_error = connection.lastError();
    }
    ~RawConnection() { QSqlDatabase::removeDatabase(m_name); }
    RawConnection(const RawConnection &) = delete;
    RawConnection &operator=(const RawConnection &) = delete;

    bool isOpen() const { return !m_error.isValid(); }
    const QSqlError &error() const { return m_error; }

    bool run(const QString &sql, const QVariantList &values = {})
    {
        QVariant ignored;
        return read(sql, ignored, values);
    }

    // Nilai pertama dari baris pertama, atau kosong kalau tidak ada baris.
    bool read(const QString &sql, QVariant &value, const QVariantList &values = {})
    {
        QSqlQuery q(QSqlDatabase::database(m_name, false));
        bool good = q.prepare(sql);
        for (const auto &v : values)
            q.addBindValue(v);
        good = good && q.exec();
        if (good && q.next())
            value = q.value(0);
        if (!good || q.lastError().isValid()) {
            m_error = q.lastError();
            return false;
        }
        return true;
    }

private:
    QString m_name;
    QSqlError m_error;
};

std::optional<qint64> number(const QVariant &value)
{
    return value.isNull() ? std::nullopt : std::optional(value.toLongLong());
}

} // namespace

QList<Migration> builtinMigrations()
{
    QList<Migration> list;
    for (const int version : {1, 2}) {
        QFile file(u":/kscore/schema_v%1.sql"_s.arg(version));
        if (!file.open(QIODevice::ReadOnly))
            qFatal("schema_v%d.sql tidak ada di dalam program", version);
        list << Migration{version, QString::fromUtf8(file.readAll())};
    }
    return list;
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

qint64 Database::changeCount() const
{
    Query q(*this, u"SELECT total_changes()"_s);
    return q.next() ? q.i64(0) : 0;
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
    if (QFile file(path); file.exists() && !(file.permissions() & QFile::WriteUser)) // misalnya disalin dari CD
        file.setPermissions(file.permissions() | QFile::WriteUser);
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

    // Kalau program lain sedang memegang filenya, misalnya menyalinnya ke flashdisk, SQLite diam-diam membukanya hanya
    // untuk dibaca. Tidak ada yang bisa disimpan sampai aplikasinya dibuka ulang, jadi ditunggu dulu sampai bisa ditulis.
    for (int waited = 0;; waited += 100) {
        QSqlError refused;
        {
            // Dicoba dengan menulis sungguhan lalu dibatalkan. BEGIN IMMEDIATE saja tidak ditolak.
            QSqlQuery q(connection);
            const bool writable = q.exec(u"BEGIN"_s) && q.exec(u"PRAGMA user_version = "_s + QString::number(version.toInt()));
            refused = q.lastError();
            q.exec(u"ROLLBACK"_s);
            if (writable)
                break;
        }
        if ((refused.nativeErrorCode().toInt() & 0xff) != kReadOnlyFile || waited >= kWriteWaitMs)
            return Error{classify(refused), {}, refused.text()};
        connection.close();
        QThread::msleep(100);
        if (!connection.open())
            return {ErrorCode::DatabaseUnavailable, {}, connection.lastError().text()};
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

Result<DatabaseInfo> Database::probe(const QString &path)
{
    RawConnection raw(path, kReadOnly);
    if (!raw.isOpen())
        return {ErrorCode::DatabaseUnavailable, {}, raw.error().text()};
    const auto failed = [&]() -> Error {
        // Bukan file SQLite sama sekali berarti bukan milik kita, bukan cadangan yang rusak.
        const bool foreign = (raw.error().nativeErrorCode().toInt() & 0xff) == kNotADatabase;
        return {foreign ? ErrorCode::NotKasirStok : classify(raw.error()), {}, raw.error().text()};
    };
    QVariant applicationId, version, health, items, owners, lastSale, made, history, shop;
    if (!raw.read(u"PRAGMA application_id"_s, applicationId) || !raw.read(u"PRAGMA user_version"_s, version))
        return failed();
    if (applicationId.toInt() != kApplicationId)
        return ErrorCode::NotKasirStok;
    if (version.toInt() > builtinMigrations().last().version)
        return ErrorCode::DatabaseTooNew;
    if (!raw.read(u"PRAGMA integrity_check(1)"_s, health))
        return failed();
    if (health.toString() != "ok"_L1)
        return {ErrorCode::DatabaseCorrupt, {}, health.toString()};
    if (!raw.read(u"SELECT count(*) FROM items WHERE archived = 0"_s, items)
        || !raw.read(u"SELECT count(*) FROM users WHERE role = 1"_s, owners)
        || !raw.read(u"SELECT created_at FROM sales ORDER BY id DESC LIMIT 1"_s, lastSale)
        || !raw.read(u"SELECT value FROM settings WHERE key = 'backup.made'"_s, made)
        || !raw.read(historySql(version.toInt()), history) || !raw.read(u"SELECT value FROM settings WHERE key = 'shop.name'"_s, shop))
        return failed();
    return DatabaseInfo{version.toInt(), items.toInt(), owners.toInt() > 0, number(lastSale), number(made), history.toLongLong(), shop.toString()};
}

void Database::settle(const QString &path)
{
    RawConnection raw(path, u"QSQLITE_BUSY_TIMEOUT=5000"_s);
    QVariant ignored;
    if (raw.isOpen())
        raw.read(u"SELECT count(*) FROM sqlite_master"_s, ignored);
}

std::optional<qint64> Database::history(const QString &path)
{
    RawConnection raw(path, kReadOnly);
    QVariant version, value;
    return raw.isOpen() && raw.read(u"PRAGMA user_version"_s, version) && raw.read(historySql(version.toInt()), value) ? number(value)
                                                                                                                      : std::nullopt;
}

bool Database::continues(const QString &older, const QString &newer)
{
    RawConnection a(older, kReadOnly), b(newer, kReadOnly);
    QVariant version;
    if (!a.isOpen() || !b.isOpen() || !a.read(u"PRAGMA user_version"_s, version))
        return false;
    // Barisnya tidak pernah dihapus, dan nomor beserta waktunya tidak pernah diubah. Keduanya hanya cocok kalau memang
    // baris yang sama.
    struct Row
    {
        int since; // versi database yang pertama punya tabelnya
        QString last, time, find;
    };
    for (const auto &[since, last, time, find] :
         {Row{1, u"SELECT max(id) FROM stock_moves"_s, u"SELECT at FROM stock_moves WHERE id = ?"_s, u"SELECT 1 FROM stock_moves WHERE id = ? AND at = ?"_s},
          Row{1, u"SELECT max(id) FROM items"_s, u"SELECT created_at FROM items WHERE id = ?"_s, u"SELECT 1 FROM items WHERE id = ? AND created_at = ?"_s},
          Row{2, u"SELECT max(id) FROM cash_moves"_s, u"SELECT at FROM cash_moves WHERE id = ?"_s, u"SELECT 1 FROM cash_moves WHERE id = ? AND at = ?"_s},
          Row{2, u"SELECT max(id) FROM debt_entries"_s, u"SELECT at FROM debt_entries WHERE id = ?"_s,
              u"SELECT 1 FROM debt_entries WHERE id = ? AND at = ?"_s}}) {
        if (version.toInt() < since)
            continue; // tabelnya belum ada, jadi belum ada isinya
        QVariant id, when, found;
        if (!a.read(last, id))
            return false;
        if (id.isNull())
            continue; // belum ada isinya
        if (!a.read(time, when, {id}) || !b.read(find, found, {id, when}) || found.isNull())
            return false;
    }
    return true;
}

Result<void> Database::snapshot(const QString &from, const QString &to, qint64 madeAt, bool keepSource)
{
    {
        RawConnection source(from, keepSource ? kReadOnly : u"QSQLITE_BUSY_TIMEOUT=5000"_s);
        if (!source.isOpen() || !source.run(u"VACUUM INTO ?"_s, {to}))
            return {classify(source.error()), {}, source.error().text()};
    }
    // Antivirus dan program sinkronisasi membuka file yang baru muncul sebentar, dan selama itu tidak bisa ditulis.
    for (int waited = 0;; waited += 100) {
        QSqlError refused;
        {
            RawConnection copy(to, u"QSQLITE_BUSY_TIMEOUT=5000"_s);
            if (copy.isOpen() && copy.run(u"PRAGMA journal_mode = DELETE"_s)
                && copy.run(u"INSERT INTO settings(key, value) VALUES ('backup.made', ?)"
                            " ON CONFLICT(key) DO UPDATE SET value = excluded.value"_s,
                            {QString::number(madeAt)}))
                return {};
            refused = copy.error();
        }
        if (waited >= kWriteWaitMs)
            return {ErrorCode::SaveFailed, {}, refused.text()};
        QThread::msleep(100);
    }
}

Query::Query(const Database &db, const QString &sql, const QVariantList &values)
    : m_query(QSqlDatabase::database(db.m_connection, false))
{
    if (db.m_refused > 0) // transaksinya tidak bisa dimulai
        return;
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
    if (m_db.m_refused > 0 || (m_db.m_depth == 0 && !m_db.run(u"BEGIN IMMEDIATE"_s))) {
        ++m_db.m_refused;
        m_refused = true;
        return;
    }
    if (m_db.m_depth == 0)
        m_db.m_doomed = false;
    ++m_db.m_depth;
    m_active = true;
}

Transaction::~Transaction()
{
    if (m_refused)
        --m_db.m_refused;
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
