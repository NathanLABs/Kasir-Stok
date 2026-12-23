// Aplikasi dimatikan paksa di saat acak, seperti komputer yang tiba-tiba mati.
#include "support.h"

#include <QProcess>
#include <QRandomGenerator>
#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

class TstCrash : public QObject
{
    Q_OBJECT
private slots:
    void dimatikanPaksa_data()
    {
        QTest::addColumn<uint>("seed");
        for (const uint seed : {1u, 2u, 3u, 4u})
            QTest::newRow(qPrintable(QString::number(seed))) << seed;
    }

    void dimatikanPaksa()
    {
        QFETCH(uint, seed);
        Shop shop;
        shop.seedMockItems();
        QRandomGenerator random(seed);
        int total = 0;
        for (int round = 0; round < 5; ++round) {
            shop.closeDb();
            QProcess writer;
            writer.start(QStringLiteral(KS_CRASH_WRITER), {shop.path()});
            QVERIFY(writer.waitForReadyRead(10000));
            QTest::qWait(random.bounded(50, 400));
            writer.kill();
            QVERIFY(writer.waitForFinished(10000));
            QVERIFY(writer.exitStatus() == QProcess::CrashExit);

            shop.reopenDb();
            Query health(*shop.db, u"PRAGMA integrity_check"_s);
            QVERIFY(health.next());
            QCOMPARE(health.text(0), u"ok"_s);
            QVERIFY2(shop.verifyAll().isEmpty(), qPrintable(u"putaran %1: %2"_s.arg(round).arg(shop.verifyAll())));

            const auto printed = QString::fromLatin1(writer.readAllStandardOutput()).split(u'\n', Qt::SkipEmptyParts);
            for (const auto &id : printed) {
                Query sale(*shop.db, u"SELECT 1 FROM sales WHERE id = ?"_s, {id.trimmed().toLongLong()});
                QVERIFY2(sale.next(), qPrintable(u"transaksi %1 hilang"_s.arg(id)));
            }
            total += int(printed.size());
            (void)shop.drafts->loadActive(); // keranjang yang tertinggal tidak membuat macet
        }
        QVERIFY2(total > 25, qPrintable(QString::number(total)));
    }
};

QTEST_GUILESS_MAIN(TstCrash)
#include "tst_crash.moc"
