#include "app/google/signin.h"
#include "app/google/tokenstore.h"
#include "fakegoogle.h"

#include <QElapsedTimer>
#include <QFile>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QSignalSpy>
#include <QTcpSocket>
#include <QTemporaryDir>
#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

QStringList logged;
QtMessageHandler before = nullptr;

void keepLog(QtMsgType type, const QMessageLogContext &context, const QString &text)
{
    logged << text;
    before(type, context, text);
}

struct SignIn
{
    explicit SignIn(FakeGoogle &google) : google(google), signIn(google.config(), network)
    {
        network.setProxy(QNetworkProxy::NoProxy);
        signIn.setBrowser([this](const QUrl &url) {
            opened << url;
            return this->google.browse(url);
        });
        QObject::connect(&signIn, &GoogleSignIn::succeeded, &signIn, [this](const GoogleTokens &t) { tokens = t; });
        QObject::connect(&signIn, &GoogleSignIn::failed, &signIn, [this](const Error &e) { error = e; });
    }
    bool settled() const { return tokens || error; }
    void run()
    {
        signIn.start();
        QTRY_VERIFY_WITH_TIMEOUT(settled(), 5000);
    }
    QString value(const char *name) const { return QUrlQuery(opened.last()).queryItemValue(QString::fromLatin1(name), QUrl::FullyDecoded); }

    FakeGoogle &google;
    QNetworkAccessManager network;
    GoogleSignIn signIn;
    QList<QUrl> opened;
    std::optional<GoogleTokens> tokens;
    std::optional<Error> error;
};

} // namespace

class TstGoogleSignin : public QObject
{
    Q_OBJECT
private slots:
    void initTestCase() { before = qInstallMessageHandler(keepLog); }

    void masuk_dapatToken()
    {
        FakeGoogle google;
        SignIn s(google);
        s.run();
        QVERIFY(s.tokens);
        QVERIFY(!s.tokens->access.isEmpty() && !s.tokens->refresh.isEmpty());
        QCOMPARE(s.tokens->seconds, 3599);
        QVERIFY(!s.signIn.isRunning());
        QTRY_VERIFY(google.lastPage.contains("Kembali ke Kasir Stok"));
    }

    // cocok dengan aturan Google untuk aplikasi desktop
    void alamatLogin_sesuaiAturan()
    {
        FakeGoogle google;
        SignIn s(google);
        google.consent = FakeGoogle::Consent::Nothing;
        s.signIn.start();
        QCOMPARE(s.value("response_type"), u"code"_s);
        QCOMPARE(s.value("scope"), u"https://www.googleapis.com/auth/drive.file"_s);
        QCOMPARE(s.value("code_challenge_method"), u"S256"_s);
        QCOMPARE(s.value("code_challenge").size(), 43);
        QVERIFY(s.value("state").size() >= 32);
        static const QRegularExpression local(u"^http://127\\.0\\.0\\.1:\\d{4,5}$"_s);
        QVERIFY2(local.match(s.value("redirect_uri")).hasMatch(), qPrintable(s.value("redirect_uri")));
        QVERIFY(!s.opened.last().toString().contains(google.config().clientSecret));
        const auto state = s.value("state"), challenge = s.value("code_challenge");
        s.signIn.start();
        QVERIFY(s.value("state") != state);
        QVERIFY(s.value("code_challenge") != challenge);
    }

    void ditolakDiGoogle_dibatalkan()
    {
        FakeGoogle google;
        google.consent = FakeGoogle::Consent::Deny;
        SignIn s(google);
        s.run();
        QCOMPARE(s.error->code, ErrorCode::GoogleCancelled);
        QTRY_VERIFY(google.lastPage.contains("Login dibatalkan"));
    }

    void izinTidakDiberikan_diberiTahu()
    {
        FakeGoogle google;
        google.consent = FakeGoogle::Consent::WithoutPermission;
        SignIn s(google);
        s.run();
        QCOMPARE(s.error->code, ErrorCode::GoogleNotAllowed);
    }

    void dibatalkanDiAplikasi_alamatnyaDitutup()
    {
        FakeGoogle google;
        google.consent = FakeGoogle::Consent::Nothing;
        SignIn s(google);
        s.signIn.start();
        const QUrl local(s.value("redirect_uri"));
        s.signIn.cancel();
        QCOMPARE(s.error->code, ErrorCode::GoogleCancelled);
        QTcpSocket late;
        QTest::qWait(20);
        late.connectToHost(QHostAddress::LocalHost, quint16(local.port()));
        QVERIFY(!late.waitForConnected(300));
    }

    void terlaluLama_berhenti()
    {
        FakeGoogle google;
        google.consent = FakeGoogle::Consent::Nothing;
        SignIn s(google);
        s.signIn.setTimeLimit(30);
        s.run();
        QCOMPARE(s.error->code, ErrorCode::GoogleTooSlow);
    }

    // halaman lain di komputer ini tidak bisa menyelipkan login orang lain
    void stateSalah_ditolakDanTetapMenunggu()
    {
        FakeGoogle google;
        google.consent = FakeGoogle::Consent::Nothing;
        SignIn s(google);
        s.signIn.start();
        const auto root = s.value("redirect_uri");
        const auto get = [&](const QString &path) {
            auto *reply = s.network.get(QNetworkRequest(QUrl(root + path)));
            QSignalSpy done(reply, &QNetworkReply::finished);
            [&] { QVERIFY(done.wait(3000)); }();
            reply->deleteLater();
            return reply->attribute(QNetworkRequest::HttpStatusCodeAttribute).toInt();
        };
        QCOMPARE(get(u"/?code=curian&state=salah"_s), 400);
        QCOMPARE(get(u"/?code=curian"_s), 404);
        QCOMPARE(get(u"/favicon.ico"_s), 404);
        QVERIFY(!s.settled());
        QCOMPARE(google.count(u"/token"_s), 0);
        google.consent = FakeGoogle::Consent::Allow;
        s.signIn.openAgain();
        QTRY_VERIFY(s.settled());
        QVERIFY(s.tokens);
    }

    void sambunganKosong_tidakMengganggu()
    {
        FakeGoogle google;
        google.consent = FakeGoogle::Consent::Nothing;
        SignIn s(google);
        s.signIn.start();
        QTcpSocket idle, broken;
        idle.connectToHost(QHostAddress::LocalHost, quint16(QUrl(s.value("redirect_uri")).port()));
        broken.connectToHost(QHostAddress::LocalHost, quint16(QUrl(s.value("redirect_uri")).port()));
        QVERIFY(idle.waitForConnected() && broken.waitForConnected());
        broken.write(QByteArray(40'000, 'x'));
        QTRY_COMPARE(broken.state(), QAbstractSocket::UnconnectedState);
        google.browse(s.opened.last()); // Consent::Nothing, tidak terjadi apa-apa
        QVERIFY(!s.settled());
        google.consent = FakeGoogle::Consent::Allow;
        s.signIn.openAgain();
        QTRY_VERIFY(s.tokens);
    }

    void loginKedua_menggantikanYangPertama()
    {
        FakeGoogle google;
        google.consent = FakeGoogle::Consent::Nothing;
        SignIn s(google);
        s.signIn.start();
        const auto first = s.opened.last();
        s.signIn.start();
        google.consent = FakeGoogle::Consent::Allow;
        google.browse(first);
        QTest::qWait(80);
        QVERIFY(!s.settled());
        s.signIn.openAgain();
        QTRY_VERIFY(s.tokens);
        QCOMPARE(google.count(u"/token"_s), 1);
    }

    void internetPutusWaktuTukarKode()
    {
        FakeGoogle google;
        google.troubles << FakeGoogle::Trouble{0, {}, 5, u"/token"_s};
        SignIn s(google);
        s.run();
        QCOMPARE(s.error->code, ErrorCode::GoogleOffline);
    }

    void tanpaRahasiaAplikasi_tetapBisa()
    {
        FakeGoogle google;
        google.secretNeeded = false;
        SignIn s(google);
        s.run();
        QVERIFY(s.tokens);
        QVERIFY(!google.requests.last().body.contains("client_secret"));
    }

    void simpanan_terkunciDanBisaDibaca()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath(u"google.dat"_s);
        const TokenStore store(path);
        QVERIFY(!store.load());
        QVERIFY(store.save({u"1//RAHASIA"_s, u"berkah@example.com"_s, QDateTime({2026, 12, 26}, {20, 0}), u"klien-a"_s}).ok());
        const auto account = store.load();
        QVERIFY(account);
        QCOMPARE(account->refreshToken, u"1//RAHASIA"_s);
        QCOMPARE(account->email, u"berkah@example.com"_s);
        QCOMPARE(account->client, u"klien-a"_s);
        QFile file(path);
        QVERIFY(file.open(QIODevice::ReadOnly));
        const auto raw = file.readAll();
        QVERIFY(!raw.contains("RAHASIA") && !raw.contains("berkah"));
        file.close();
        store.clear();
        QVERIFY(!QFile::exists(path));
    }

    void simpananRusak_dianggapBelumMasuk()
    {
        QTemporaryDir dir;
        const auto path = dir.filePath(u"google.dat"_s);
        const TokenStore store(path);
        for (const QByteArray &bad : {QByteArray(), QByteArray("bukan"), QByteArray(5000, 'x')}) {
            QFile file(path);
            QVERIFY(file.open(QIODevice::WriteOnly));
            file.write(bad);
            file.close();
            QVERIFY(!store.load());
        }
        QVERIFY(store.save({u"baru"_s, {}, {}, {}}).ok());
        QCOMPARE(store.load()->refreshToken, u"baru"_s);
    }

    void simpananTidakBisaDitulis_error()
    {
        QTemporaryDir dir;
        QCOMPARE(TokenStore(dir.filePath(u"tidak/ada/google.dat"_s)).save({u"x"_s, {}, {}, {}}).error().code, ErrorCode::SaveFailed);
    }

    void log_tidakMemuatRahasia()
    {
        QVERIFY(!logged.isEmpty());
        for (const auto &line : logged)
            QVERIFY2(!line.contains("RAHASIA"_L1) && !line.contains("berkah@"_L1), qPrintable(line));
    }

    void cleanupTestCase() { qInstallMessageHandler(before); }
};

QTEST_MAIN(TstGoogleSignin)
#include "tst_google_signin.moc"
