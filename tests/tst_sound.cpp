#include "app/sound.h"

#include <QTest>
#include <QtEndian>

using namespace ks;
using namespace Qt::StringLiterals;

class TstSound : public QObject
{
    Q_OBJECT
private slots:
    void bentuknyaBenar()
    {
        for (const auto beep : {Beep::Ok, Beep::Fail}) {
            const auto wave = beepWave(beep);
            QVERIFY(wave.startsWith("RIFF"));
            QCOMPARE(wave.sliced(8, 8), "WAVEfmt "_ba);
            const auto size = qFromLittleEndian<quint32>(wave.constData() + 4);
            QCOMPARE(qsizetype(size) + 8, wave.size());
            QVERIFY(wave.size() > 2000 && wave.size() < 40'000); // pendek
            QCOMPARE(qAbs(int(qFromLittleEndian<qint16>(wave.constData() + 44))), 0); // tidak meletup di awal
        }
        QVERIFY(beepWave(Beep::Ok) != beepWave(Beep::Fail));
    }
};

QTEST_GUILESS_MAIN(TstSound)
#include "tst_sound.moc"
