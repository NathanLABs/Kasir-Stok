#include "app/google/tokenstore.h"

#include <QFile>
#include <QTemporaryDir>
#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

class TstGoogleSignin : public QObject
{
    Q_OBJECT
private slots:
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
};

QTEST_MAIN(TstGoogleSignin)
#include "tst_google_signin.moc"
