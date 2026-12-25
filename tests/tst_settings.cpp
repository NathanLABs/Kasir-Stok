#include "core/audit.h"
#include "core/settings.h"
#include "support.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

class TstSettings : public QObject
{
    Q_OBJECT
private slots:
    void nilaiAwal()
    {
        TestShop shop;
        const Settings s(*shop.db);
        QCOMPARE(s.receipt().paperMm, 58);
        QCOMPARE(s.receipt().autoPrint, true);
        QCOMPARE(s.receipt().printerName, QString());
        QCOMPARE(s.cashier().weighStep, 100);
        QCOMPARE(s.cashier().discountLimit, 5000);
        QCOMPARE(s.cashier().sound, true);
        QCOMPARE(s.shop().name, QString());
        QCOMPARE(s.language(), QString());
        QVERIFY(s.asset(AssetKey::Logo).isEmpty());
    }

    void simpanLaluBukaUlang()
    {
        TestShop shop;
        QByteArray png(70000, 'q');
        png[0] = '\0';
        {
            Settings s(*shop.db);
            QVERIFY(s.setShop({u"Toko \"Berkah\" & Co"_s, u"Jl. Melati No. 8"_s, u"0812"_s, u"Terima kasih"_s}).ok());
            QVERIFY(s.setReceipt({u"POS-58"_s, 80, false}).ok());
            QVERIFY(s.setCashier({500, 0, false, false}).ok());
            QVERIFY(s.setBackup({u"E:/cadangan"_s, u"1A2B-3C4D"_s, u"cadangan"_s}).ok());
            QVERIFY(s.setLanguage(u"en"_s).ok());
            QVERIFY(s.setAsset(AssetKey::Qris, png).ok());
        }
        shop.closeDb();
        shop.reopenDb();
        const Settings s(*shop.db);
        QCOMPARE(s.shop().name, u"Toko \"Berkah\" & Co"_s);
        QCOMPARE(s.shop().footer, u"Terima kasih"_s);
        QCOMPARE(s.receipt().printerName, u"POS-58"_s);
        QCOMPARE(s.receipt().paperMm, 80);
        QCOMPARE(s.receipt().autoPrint, false);
        QCOMPARE(s.cashier().weighStep, 500);
        QCOMPARE(s.cashier().discountLimit, 0);
        QCOMPARE(s.cashier().sound, false);
        QCOMPARE(s.cashier().askOpening, false);
        QCOMPARE(s.backup().volumeSerial, u"1A2B-3C4D"_s);
        QCOMPARE(s.language(), u"en"_s);
        QCOMPARE(s.asset(AssetKey::Qris), png);
        QVERIFY(s.asset(AssetKey::Logo).isEmpty());
    }

    void hapusGambar()
    {
        TestShop shop;
        Settings s(*shop.db);
        QVERIFY(s.setAsset(AssetKey::Logo, "png").ok());
        QVERIFY(s.setAsset(AssetKey::Logo, {}).ok());
        QVERIFY(s.asset(AssetKey::Logo).isEmpty());
        QCOMPARE(shop.number(u"SELECT count(*) FROM assets"_s), 0);
    }

    void nilaiRusak_kembaliKeAwal()
    {
        TestShop shop;
        QVERIFY(shop.exec(u"INSERT INTO settings(key, value) VALUES ('receipt.paper', '77'), ('cashier.step', 'abc'),"
                          " ('cashier.limit', '-5')"_s));
        const Settings s(*shop.db);
        QCOMPARE(s.receipt().paperMm, 58);
        QCOMPARE(s.cashier().weighStep, 100);
        QCOMPARE(s.cashier().discountLimit, 5000);
    }

    void audit_menyimpanPelakuDanIsi()
    {
        TestShop shop;
        QVERIFY(shop.exec(u"INSERT INTO users(id, name, role, pin_hash, pin_salt, pin_rounds)"
                          " VALUES (1, 'A', 1, x'00', x'00', 1), (2, 'B', 0, x'00', x'00', 1)"_s));
        QVERIFY(audit(*shop.db, shop.clock, Actor{2, 1}, u"price"_s, QJsonObject{{u"lama"_s, 3500}, {u"baru"_s, 4000}}));
        Query q(*shop.db, u"SELECT at, user_id, approved_by, action, detail FROM audit_log"_s);
        QVERIFY(q.next());
        QCOMPARE(q.i64(0), shop.clock.now().toMSecsSinceEpoch());
        QCOMPARE(q.i64(1), 2);
        QCOMPARE(q.i64(2), 1);
        QCOMPARE(q.text(3), u"price"_s);
        QCOMPARE(QJsonDocument::fromJson(q.text(4).toUtf8()).object().value(u"baru"_s).toInt(), 4000);
    }
};

QTEST_GUILESS_MAIN(TstSettings)
#include "tst_settings.moc"
