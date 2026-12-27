#include "app/google/googlesheets.h"

#include "app/appcontext.h"
#include "app/language.h"
#include "core/reporttables.h"

#include <QCryptographicHash>
#include <QDesktopServices>
#include <QFuture>
#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkProxy>
#include <QPromise>
#include <QThreadPool>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kSoonSeconds = 2;
constexpr int kAfterStartSeconds = 10;
constexpr int kRetryMinutes[] = {1, 5, 15, 30, 60};

QUrl linkTo(const QString &file)
{
    return file.isEmpty() ? QUrl() : QUrl(u"https://docs.google.com/spreadsheets/d/"_s + file);
}

QString keyOf(const QDate &month)
{
    return month.toString(u"yyyy-MM"_s);
}

} // namespace

struct GoogleSheets::Engine
{
    explicit Engine(const GoogleConfig &config)
        : signIn(config, network), client(config, network), report(config, client), month(config, client)
    {
    }

    QNetworkAccessManager network;
    GoogleSignIn signIn;
    GoogleClient client;
    SheetWriter report, month;
};

GoogleSheets::GoogleSheets(AppContext &context) : m_context(context), m_store(context.dataDir() + u"/google.dat"_s)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &GoogleSheets::update);
    setConfig(GoogleConfig::builtIn());
}

GoogleSheets::~GoogleSheets() = default;

void GoogleSheets::setConfig(const GoogleConfig &config)
{
    dataClosing();
    m_engine.reset();
    m_config = config;
    loadAccount();
    emit changed();
}

void GoogleSheets::setPace(int ms)
{
    m_pace = ms;
    if (m_engine)
        m_engine->client.setPace(ms);
}

void GoogleSheets::loadAccount()
{
    m_account = isAvailable() ? m_store.load() : std::nullopt;
    if (m_account && m_account->client != m_config.clientId)
        m_account.reset();
}

// baru dibuat waktu dipakai, supaya aplikasinya tetap cepat terbuka
GoogleSheets::Engine &GoogleSheets::engine()
{
    if (m_engine)
        return *m_engine;
    m_engine = std::make_unique<Engine>(m_config);
    auto &e = *m_engine;
    e.client.setPace(m_pace);
    if (m_browser)
        e.signIn.setBrowser(m_browser);
    if (m_account)
        e.client.setLogin(m_account->refreshToken);
    connect(&e.signIn, &GoogleSignIn::succeeded, this, [this](const GoogleTokens &tokens) {
        m_signingIn = m_sending = false;
        m_unfinished.clear();
        m_engine->report.stop();
        m_engine->month.stop();
        m_updating.reset();
        m_engine->client.setLogin(tokens.refresh, tokens);
        keep({tokens.refresh, {}, m_context.clock().now(), m_config.clientId});
        m_problem.reset();
        askEmail();
        emit changed();
        m_timer.start(0);
    });
    connect(&e.signIn, &GoogleSignIn::failed, this, [this](const Error &error) {
        m_signingIn = false;
        emit changed();
        emit signInFailed(error);
    });
    connect(&e.client, &GoogleClient::expired, this, &GoogleSheets::loginLost);
    connect(&e.client, &GoogleClient::renewed, this, [this](const QString &token) {
        auto account = *m_account;
        account.refreshToken = token;
        keep(account);
    });
    return e;
}

// mencari proxy Windows bisa makan beberapa detik, jangan sampai layarnya ikut berhenti
void GoogleSheets::withNetwork(std::function<void()> then)
{
    auto &network = engine().network;
    if (!m_config.systemProxy) {
        network.setProxy(QNetworkProxy::NoProxy);
        return then();
    }
    QPromise<QNetworkProxy> promise;
    auto found = promise.future();
    QThreadPool::globalInstance()->start([promise = std::move(promise), url = m_config.sheets]() mutable {
        promise.start();
        promise.addResult(QNetworkProxyFactory::systemProxyForQuery(QNetworkProxyQuery(url)).value(0, QNetworkProxy::NoProxy));
        promise.finish();
    });
    found.then(this, [this, round = m_round, then = std::move(then)](const QNetworkProxy &proxy) {
        if (round != m_round)
            return;
        engine().network.setProxy(proxy);
        then();
    });
}

void GoogleSheets::keep(const GoogleAccount &account)
{
    m_account = account;
    if (const auto saved = m_store.save(account); !saved.ok())
        qWarning("%s", qPrintable(saved.error().detail));
}

void GoogleSheets::askEmail()
{
    engine().client.call("GET", QUrl(m_config.drive.toString() + u"/about?fields=user(emailAddress)"_s), {}, [this](const Result<QJsonObject> &answer) {
        if (!answer.ok() || !m_account)
            return;
        auto account = *m_account;
        account.email = answer.value()["user"_L1]["emailAddress"_L1].toString();
        keep(account);
        emit changed();
    });
}

void GoogleSheets::signIn()
{
    if (!isAvailable())
        return;
    m_signingIn = true;
    emit changed();
    withNetwork([this] {
        if (m_signingIn)
            engine().signIn.start();
    });
}

void GoogleSheets::openBrowserAgain()
{
    if (m_signingIn)
        engine().signIn.openAgain();
}

void GoogleSheets::open(const QUrl &file)
{
    if (!(m_browser ? m_browser(file) : QDesktopServices::openUrl(file)))
        qWarning("Browser tidak bisa dibuka");
}

void GoogleSheets::cancelSignIn()
{
    if (!std::exchange(m_signingIn, false))
        return;
    if (engine().signIn.isRunning())
        return engine().signIn.cancel();
    emit changed();
    emit signInFailed({ErrorCode::GoogleCancelled});
}

void GoogleSheets::signOut()
{
    dataClosing();
    if (m_account) {
        engine().client.forgetLogin();
        withNetwork([this, token = m_account->refreshToken] { engine().client.revoke(token, [this] { emit stillAllowed(); }); });
    }
    m_account.reset();
    m_store.clear();
    m_unfinished.clear();
    m_problem.reset();
    (void)setAutomatic(false);
    (void)m_context.settings().setRaw({{u"google.last"_s, {}}, {u"google.file"_s, {}}});
    emit changed();
}

void GoogleSheets::loginLost()
{
    m_account.reset();
    m_store.clear();
    m_problem = Error{ErrorCode::GoogleExpired};
    m_timer.stop();
    emit changed();
    if (needsOwner())
        emit ownerNeeded();
}

QString GoogleSheets::titled(const QString &title) const
{
    const auto shop = m_context.settings().shop().name;
    return shop.isEmpty() ? title : title + u", "_s + shop;
}

// cadangan bisa dipakai untuk membuka toko lain, file toko asalnya jangan sampai tertimpa
QJsonObject GoogleSheets::monthFiles() const
{
    const auto place = QString::fromLatin1(QCryptographicHash::hash(QSysInfo::machineUniqueId() + m_context.dataDir().toUtf8(), QCryptographicHash::Sha256).toHex().first(16));
    const auto files = QJsonDocument::fromJson(m_context.settings().raw(u"google.months"_s).toUtf8()).object();
    return files["place"_L1].toString() == place ? files : QJsonObject{{u"place"_s, place}};
}

void GoogleSheets::send(const QString &title, const QList<SheetTable> &tables)
{
    if (m_sending)
        return;
    m_sending = true;
    emit changed();
    withNetwork([this, title, tables] {
        if (!m_sending)
            return;
        engine().report.start({m_unfinished, titled(title), tables}, [this](const QString &file) { m_unfinished = file; }, [this](const Result<QString> &file) {
            m_sending = false;
            if (file.ok())
                m_unfinished.clear();
            emit changed();
            emit sent(file.ok() ? linkTo(file.value()) : QUrl(), file.ok() ? std::nullopt : std::optional(file.error()));
        });
    });
}

void GoogleSheets::stopSending()
{
    if (!std::exchange(m_sending, false))
        return;
    engine().report.stop();
    emit changed();
}

bool GoogleSheets::automatic() const
{
    return m_context.settings().raw(u"google.auto"_s) == "1"_L1;
}

Result<void> GoogleSheets::setAutomatic(bool on)
{
    const auto saved = m_context.settings().setRaw({{u"google.auto"_s, on ? u"1"_s : u"0"_s},
                                                    {u"google.seen"_s, QString::number(toStored(m_context.clock().now()))},
                                                    {u"google.pending"_s, on ? m_context.settings().raw(u"google.pending"_s) : QString()}});
    if (!on)
        m_problem.reset();
    emit changed();
    return saved;
}

QList<QDate> GoogleSheets::waiting() const
{
    QList<QDate> months;
    if (!m_context.isOpen())
        return months;
    for (const auto &key : m_context.settings().raw(u"google.pending"_s).split(u',', Qt::SkipEmptyParts)) {
        if (const auto month = QDate::fromString(key + u"-01"_s, Qt::ISODate); month.isValid())
            months << month;
    }
    return months;
}

void GoogleSheets::setWaiting(const QList<QDate> &months)
{
    QStringList keys;
    for (const auto &month : months)
        keys << keyOf(month);
    keys.sort();
    keys.removeDuplicates();
    (void)m_context.settings().setRaw({{u"google.pending"_s, keys.join(u',')}});
}

void GoogleSheets::registerClosed(qint64 shiftId)
{
    if (!isAvailable() || !automatic())
        return;
    const auto shift = m_context.shifts().shift(shiftId);
    if (!shift)
        return;
    auto &settings = m_context.settings();
    auto since = toStored(shift->openedAt);
    if (const auto seen = settings.raw(u"google.seen"_s).toLongLong(); seen > 0)
        since = qMin(since, seen);
    const auto months = m_context.reports().changedMonths(fromStored(since));
    (void)settings.setRaw({{u"google.seen"_s, QString::number(toStored(m_context.clock().now()))}});
    if (months.isEmpty())
        return;
    if (m_updating && months.contains(*m_updating))
        m_again = true;
    setWaiting(waiting() + months);
    m_failures = 0;
    emit changed();
    if (isSignedIn() && !m_updating)
        m_timer.start(kSoonSeconds * m_pace);
}

void GoogleSheets::sendNow()
{
    const auto today = m_context.clock().now().date();
    const QDate month(today.year(), today.month(), 1);
    if (m_updating == month)
        m_again = true;
    setWaiting(waiting() << month);
    m_failures = 0;
    update();
}

// kasir biasanya langsung menutup aplikasi setelah Tutup kasir
void GoogleSheets::sendBeforeClosing()
{
    if (!m_problem)
        update();
}

void GoogleSheets::onStart()
{
    if (isSignedIn() && !waiting().isEmpty())
        m_timer.start(kAfterStartSeconds * m_pace);
}

void GoogleSheets::update()
{
    const auto months = waiting();
    if (m_updating || !isSignedIn() || months.isEmpty())
        return;
    m_timer.stop();
    const auto month = months.first();
    m_updating = month;
    m_again = false;
    emit changed();
    withNetwork([this, month] {
        if (m_updating != month || !m_context.isOpen())
            return;
        const auto shop = m_context.settings().shop();
        const auto last = month.addMonths(1).addDays(-1);
        const auto today = qMax(m_context.clock().now().date(), m_context.reports().lastDay());
        const DateRange range{month, today >= month && today < last ? today : last};
        const auto title = titled(tr("Laporan %1").arg(uiFormat(month, u"MMMM yyyy"_s)));
        const auto file = monthFiles()[keyOf(month)].toString();
        engine().month.start({file, title, reportTables(m_context.reports(), range, shop), true}, [this, month](const QString &id) {
            auto files = monthFiles();
            files[keyOf(month)] = id;
            (void)m_context.settings().setRaw({{u"google.months"_s, QString::fromUtf8(QJsonDocument(files).toJson(QJsonDocument::Compact))}});
        }, [this, month](const Result<QString> &id) { updated(month, id); });
    });
}

void GoogleSheets::updated(const QDate &month, const Result<QString> &file)
{
    m_updating.reset();
    if (!file.ok()) {
        const bool known = needsOwner().has_value();
        m_problem = file.error();
        if (isSignedIn())
            retryLater();
        emit changed();
        if (!known && needsOwner())
            emit ownerNeeded();
        return;
    }
    m_failures = 0;
    m_problem.reset();
    if (!m_again) {
        auto months = waiting();
        months.removeAll(month);
        setWaiting(months);
    }
    (void)m_context.settings().setRaw({{u"google.last"_s, m_context.clock().now().toString(Qt::ISODate)}, {u"google.file"_s, file.value()}});
    emit changed();
    update();
}

void GoogleSheets::retryLater()
{
    const auto step = qMin<size_t>(size_t(m_failures++), std::size(kRetryMinutes) - 1);
    m_timer.start(kRetryMinutes[step] * 60 * m_pace);
}

std::optional<QDateTime> GoogleSheets::lastSent() const
{
    const auto time = QDateTime::fromString(m_context.settings().raw(u"google.last"_s), Qt::ISODate);
    return time.isValid() ? std::optional(time) : std::nullopt;
}

QUrl GoogleSheets::lastFile() const
{
    return linkTo(m_context.settings().raw(u"google.file"_s));
}

std::optional<Error> GoogleSheets::needsOwner() const
{
    if (!isAvailable() || !automatic() || waiting().isEmpty())
        return {};
    if (!isSignedIn())
        return Error{ErrorCode::GoogleExpired};
    return m_problem && m_problem->code == ErrorCode::GoogleRefused ? m_problem : std::nullopt;
}

void GoogleSheets::dataClosing()
{
    ++m_round;
    m_timer.stop();
    m_signingIn = m_sending = false;
    m_updating.reset();
    if (!m_engine)
        return;
    m_engine->signIn.stop();
    m_engine->report.stop();
    m_engine->month.stop();
    m_engine->client.stopAll();
}

void GoogleSheets::dataOpened()
{
    m_problem.reset();
    m_failures = 0;
    emit changed();
    onStart();
}

} // namespace ks
