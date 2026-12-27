#include "app/google/googlesheets.h"

#include "app/appcontext.h"
#include "app/language.h"
#include "core/reporttables.h"

#include <QDesktopServices>
#include <QFuture>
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

GoogleSheets::GoogleSheets(AppContext &context)
    : m_context(context), m_store(context.dataDir() + u"/google.dat"_s), m_notesFile(context.dataDir() + u"/google.json"_s), m_notes(GoogleNotes::load(m_notesFile))
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, [this] {
        m_tried.clear();
        update();
    });
    matchData(false);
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
        m_unfinished = {};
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
        m_revoking = true;
        withNetwork([this, token = m_account->refreshToken] {
            engine().client.revoke(token, [this](bool reached) {
                m_revoking = false;
                if (!reached)
                    emit stillAllowed();
            });
        });
    }
    m_account.reset();
    m_store.clear();
    m_unfinished = {};
    (void)setAutomatic(false);
    m_notes.last = {};
    m_notes.lastFile.clear();
    save();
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

void GoogleSheets::send(const QString &title, const QList<SheetTable> &tables)
{
    if (m_sending)
        return;
    m_sending = true;
    if (m_unfinished.title != title)
        m_unfinished = {title, {}, {}};
    emit changed();
    withNetwork([this, title, tables] {
        if (!m_sending)
            return;
        engine().report.start({.file = m_unfinished.file, .title = titled(title), .tables = tables, .tried = m_unfinished.tried},
                              {.creating = [this] { m_unfinished.tried = m_unfinished.tried.isValid() ? m_unfinished.tried : m_context.clock().now(); },
                               .created = [this](const QString &file) { m_unfinished.file = file; },
                               .done = [this](const Result<QString> &file) {
                                   m_sending = false;
                                   if (file.ok())
                                       m_unfinished = {};
                                   emit changed();
                                   emit sent(file.ok() ? linkTo(file.value()) : QUrl(), file.ok() ? std::nullopt : std::optional(file.error()));
                               }});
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
    return m_context.isOpen() && m_context.settings().raw(u"google.auto"_s) == "1"_L1;
}

Result<void> GoogleSheets::setAutomatic(bool on)
{
    const bool before = automatic();
    if (const auto saved = m_context.settings().setRaw({{u"google.auto"_s, on ? u"1"_s : u"0"_s}}); !saved.ok())
        return saved;
    m_problem.reset();
    m_refused.clear();
    m_tried.clear();
    if (on || before) {
        matchData(false);
        QList<QDate> months;
        if (m_notes.seen.isValid())
            months = m_context.reports().changedMonths(m_notes.seen);
        // selagi mati, bulan yang belum pernah dikirim tidak ikut dicatat
        if (!before)
            months.removeIf([this](const QDate &month) { return !m_notes.files.contains(month); });
        queue(months);
        if (on && isSignedIn() && !m_notes.waiting.isEmpty())
            m_timer.start(kSoonSeconds * m_pace);
    }
    emit changed();
    return {};
}

// datanya bisa sudah diganti dengan cadangan. false = data toko lain
bool GoogleSheets::matchData(bool replaced)
{
    const auto now = m_context.reports().trace();
    if (m_notes.data.firstAt == 0 || now.firstAt == 0)
        return true;
    if (now.firstAt != m_notes.data.firstAt) {
        m_notes = {};
        save();
        return false;
    }
    if (replaced || !m_context.reports().contains(m_notes.data)) {
        m_notes.data = now;
        queue(m_notes.files.keys());
    }
    return true;
}

// semua perubahan sampai sekarang dianggap sudah dihitung
void GoogleSheets::queue(QList<QDate> months)
{
    if (m_updating && months.contains(*m_updating))
        m_again = true; // yang sedang dikirim masih isi lama
    months += m_notes.waiting;
    std::ranges::sort(months);
    months.erase(std::ranges::unique(months).begin(), months.end());
    m_notes.waiting = months;
    m_notes.seen = m_context.clock().now();
    save();
}

void GoogleSheets::registerClosed(qint64 shiftId)
{
    if (!isAvailable() || !automatic())
        return;
    const auto shift = m_context.shifts().shift(shiftId);
    if (!shift)
        return;
    matchData(false);
    const auto since = m_notes.seen.isValid() ? qMin(shift->openedAt, m_notes.seen) : shift->openedAt;
    const auto months = m_context.reports().changedMonths(since);
    queue(months);
    if (months.isEmpty())
        return;
    m_failures = 0;
    emit changed();
    if (isSignedIn() && !m_updating)
        m_timer.start(kSoonSeconds * m_pace);
}

void GoogleSheets::sendNow()
{
    matchData(false);
    const auto today = m_context.clock().now().date();
    auto months = m_notes.seen.isValid() ? m_context.reports().changedMonths(m_notes.seen) : QList<QDate>();
    months << QDate(today.year(), today.month(), 1);
    queue(months);
    m_failures = 0;
    m_tried.clear();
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
    if (isSignedIn() && automatic() && !m_notes.waiting.isEmpty())
        m_timer.start(kAfterStartSeconds * m_pace);
}

void GoogleSheets::update()
{
    if (m_updating || !isSignedIn() || !automatic())
        return;
    const auto next = std::ranges::find_if(m_notes.waiting, [this](const QDate &month) { return !m_tried.contains(month); });
    if (next == m_notes.waiting.end())
        return;
    m_timer.stop();
    const auto month = *next;
    m_updating = month;
    m_again = false;
    emit changed();
    withNetwork([this, month] {
        if (m_updating != month || !m_context.isOpen())
            return;
        const auto &reports = m_context.reports();
        const auto last = month.addMonths(1).addDays(-1);
        const auto today = qMax(m_context.clock().now().date(), reports.lastDay());
        const DateRange range{month, today >= month && today < last ? today : last};
        m_notes.data = reports.trace();
        save();
        engine().month.start({.file = m_notes.files.value(month),
                              .title = titled(tr("Laporan %1").arg(uiFormat(month, u"MMMM yyyy"_s))),
                              .tables = reportTables(reports, range, m_context.settings().shop()),
                              .keepTitle = true,
                              .tried = m_notes.creating.value(month)},
                             {.creating = [this, month] {
                                  if (m_notes.creating.contains(month))
                                      return; // yang pertama yang dicari
                                  m_notes.creating[month] = m_context.clock().now();
                                  save();
                              },
                              .created = [this, month](const QString &file) {
                                  m_notes.files[month] = file;
                                  m_notes.creating.remove(month);
                                  save();
                              },
                              .done = [this, month](const Result<QString> &file) { updated(month, file); }});
    });
}

void GoogleSheets::updated(const QDate &month, const Result<QString> &file)
{
    const bool known = needsOwner().has_value();
    m_updating.reset();
    if (file.ok()) {
        m_failures = 0;
        m_problem.reset();
        m_refused.remove(month);
        if (!m_again)
            m_notes.waiting.removeAll(month);
        m_notes.last = m_context.clock().now();
        m_notes.lastFile = file.value();
        save();
    } else if (file.error().code == ErrorCode::GoogleRefused) {
        m_problem.reset();
        m_refused[month] = file.error();
    } else {
        m_problem = file.error();
    }
    // Google menjawab, jadi bulan lain tetap dikirim
    const bool reached = !m_problem || m_problem->code == ErrorCode::GoogleBusy;
    if (!file.ok() && reached)
        m_tried << month;
    emit changed();
    if (reached)
        update();
    if (!m_updating && isSignedIn() && !m_notes.waiting.isEmpty())
        retryLater();
    if (!known && needsOwner())
        emit ownerNeeded();
}

void GoogleSheets::retryLater()
{
    const auto step = qMin<size_t>(size_t(m_failures++), std::size(kRetryMinutes) - 1);
    m_timer.start(kRetryMinutes[step] * 60 * m_pace);
}

std::optional<QDateTime> GoogleSheets::lastSent() const
{
    return m_notes.last.isValid() ? std::optional(m_notes.last) : std::nullopt;
}

QUrl GoogleSheets::lastFile() const
{
    return linkTo(m_notes.lastFile);
}

std::optional<Error> GoogleSheets::problem() const
{
    return m_problem || m_refused.isEmpty() ? m_problem : std::optional(m_refused.first());
}

std::optional<Error> GoogleSheets::needsOwner() const
{
    if (!isAvailable() || !automatic() || m_notes.waiting.isEmpty())
        return {};
    if (!isSignedIn())
        return Error{ErrorCode::GoogleExpired};
    return m_refused.isEmpty() ? std::nullopt : std::optional(m_refused.first());
}

void GoogleSheets::dataClosing()
{
    ++m_round;
    m_timer.stop();
    m_wasAutomatic.reset();
    if (m_context.isOpen() && m_context.reports().trace().firstAt != 0)
        m_wasAutomatic = automatic();
    m_signingIn = m_sending = m_revoking = false;
    m_updating.reset();
    if (!m_engine)
        return;
    m_engine->signIn.stop();
    m_engine->report.stop();
    m_engine->month.stop();
    m_engine->client.stopAll();
}

void GoogleSheets::dataOpened(bool replaced)
{
    m_problem.reset();
    m_refused.clear();
    m_tried.clear();
    m_failures = 0;
    // pilihannya milik komputer ini, jadi tidak ikut mundur ke isi cadangan
    if (replaced && matchData(true) && m_wasAutomatic)
        (void)m_context.settings().setRaw({{u"google.auto"_s, *m_wasAutomatic ? u"1"_s : u"0"_s}});
    emit changed();
    onStart();
}

} // namespace ks
