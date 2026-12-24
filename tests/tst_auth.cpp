#include "core/auth.h"
#include "core/crypto.h"
#include "support.h"

#include <QRegularExpression>
#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

class TstAuth : public QObject
{
    Q_OBJECT
private slots:
    void pbkdf2_nilaiAcuan()
    {
        QCOMPARE(pbkdf2Sha256("password", "salt", 1).toHex(),
                 QByteArray("120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b"));
        QCOMPARE(pbkdf2Sha256("password", "salt", 4096).toHex(),
                 QByteArray("c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a"));
    }

    void angkaAcak_tidakBerulang()
    {
        QCOMPARE(randomBytes(16).size(), 16);
        QVERIFY(randomBytes(16) != randomBytes(16));
    }

    void pinSama_hashBerbeda()
    {
        Shop shop;
        const auto dewi = shop.auth->addCashier(u"Dewi"_s, u"5678"_s, shop.owner());
        QVERIFY(dewi.ok());
        QCOMPARE(shop.number(u"SELECT count(DISTINCT pin_hash) FROM users WHERE role = 0"_s), 2);
        QCOMPARE(shop.number(u"SELECT count(DISTINCT pin_salt) FROM users"_s), 3);
        QCOMPARE(shop.number(u"SELECT min(length(pin_salt)) FROM users"_s), 16);
        QCOMPARE(shop.number(u"SELECT min(length(pin_hash)) FROM users"_s), 32);
    }

    void putaranAwal_enamRatusRibu()
    {
        TestShop empty;
        AuthService auth(*empty.db, empty.clock);
        QVERIFY(auth.createOwner(u"Bu Siti"_s, u"1234"_s).ok());
        QCOMPARE(empty.number(u"SELECT pin_rounds FROM users"_s), 600000);
        QVERIFY(auth.verifyOwner(u"1234"_s).ok());
    }

    void pinTidakSah_ditolak()
    {
        Shop shop;
        for (const auto &pin : {u""_s, u"123"_s, u"1234567"_s, u"12a4"_s, u"12 4"_s, u"\u0661\u0662\u0663\u0664"_s}) {
            const auto r = shop.auth->addCashier(u"Dewi"_s, pin, shop.owner());
            QVERIFY2(!r.ok(), qPrintable(pin));
            QCOMPARE(r.error().code, ErrorCode::InvalidPin);
        }
        QVERIFY(shop.auth->addCashier(u"Dewi"_s, u"123456"_s, shop.owner()).ok());
    }

    void namaKasir_wajibDanUnik()
    {
        Shop shop;
        QCOMPARE(shop.auth->addCashier(u"  "_s, u"1111"_s, shop.owner()).error().code, ErrorCode::NameRequired);
        const auto r = shop.auth->addCashier(u" rina "_s, u"1111"_s, shop.owner());
        QVERIFY(!r.ok());
        QCOMPARE(r.error().code, ErrorCode::NameTaken);
        QCOMPARE(r.error().args, QStringList{u"rina"_s});
    }

    void masuk_berhasil()
    {
        Shop shop;
        const auto r = shop.auth->login(shop.cashierId, u"5678"_s);
        QVERIFY(r.ok());
        QCOMPARE(r.value().name, u"Rina"_s);
        QCOMPARE(r.value().role, Role::Cashier);
        QCOMPARE(shop.auth->login(shop.ownerId, u"1234"_s).value().role, Role::Owner);
    }

    void limaKaliSalah_terkunci()
    {
        Shop shop;
        for (int left = 4; left >= 1; --left) {
            const auto r = shop.auth->login(shop.cashierId, u"0000"_s);
            QCOMPARE(r.error().code, ErrorCode::WrongPin);
            QCOMPARE(r.error().args.at(0), QString::number(left));
        }
        const auto locked = shop.auth->login(shop.cashierId, u"0000"_s);
        QCOMPARE(locked.error().code, ErrorCode::PinLocked);
        QCOMPARE(locked.error().args.at(0), u"30 detik"_s);
        QCOMPARE(shop.auth->lockedSeconds(shop.cashierId), 30);

        shop.clock.t = shop.clock.t.addSecs(10);
        QCOMPARE(shop.auth->login(shop.cashierId, u"5678"_s).error().code, ErrorCode::PinLocked); // PIN benar pun menunggu
        QCOMPARE(shop.auth->lockedSeconds(shop.cashierId), 20);
        QVERIFY(shop.auth->login(shop.ownerId, u"1234"_s).ok()); // pengguna lain tidak ikut terkunci

        shop.clock.t = shop.clock.t.addSecs(21);
        QCOMPARE(shop.auth->lockedSeconds(shop.cashierId), 0);
        QVERIFY(shop.auth->login(shop.cashierId, u"5678"_s).ok());
        QCOMPARE(shop.auth->login(shop.cashierId, u"0000"_s).error().args.at(0), u"4"_s); // hitungan mulai lagi
    }

    void kunciBerlipat_danBertahan()
    {
        Shop shop;
        for (int i = 0; i < 4; ++i)
            QVERIFY(!shop.auth->login(shop.cashierId, u"0000"_s).ok());
        for (const int seconds : {30, 60, 120, 240, 480, 900, 900}) {
            QVERIFY(!shop.auth->login(shop.cashierId, u"0000"_s).ok());
            QCOMPARE(shop.auth->lockedSeconds(shop.cashierId), seconds);
            shop.reopenDb(); // aplikasi ditutup dan dibuka lagi
            QCOMPARE(shop.auth->lockedSeconds(shop.cashierId), seconds);
            QCOMPARE(shop.auth->login(shop.cashierId, u"5678"_s).error().code, ErrorCode::PinLocked);
            shop.clock.t = shop.clock.t.addSecs(seconds);
        }
        QVERIFY(shop.auth->login(shop.cashierId, u"5678"_s).ok());
    }

    void jamMundur_kunciTidakLebihDari15Menit()
    {
        Shop shop;
        for (int i = 0; i < 5; ++i)
            QVERIFY(!shop.auth->login(shop.cashierId, u"0000"_s).ok());
        shop.clock.t = shop.clock.t.addYears(-6);
        QCOMPARE(shop.auth->login(shop.cashierId, u"5678"_s).error().code, ErrorCode::PinLocked);
        QCOMPARE(shop.auth->lockedSeconds(shop.cashierId), 900);
        shop.clock.t = shop.clock.t.addSecs(900);
        QVERIFY(shop.auth->login(shop.cashierId, u"5678"_s).ok());
    }

    // Layar masuk mematikan papan PIN selama lockedSeconds() belum 0, jadi tidak ada percobaan baru yang membetulkannya.
    void jamMundur_kunciHabisSendiri()
    {
        Shop shop;
        for (int i = 0; i < 5; ++i)
            QVERIFY(!shop.auth->login(shop.cashierId, u"0000"_s).ok());
        shop.clock.t = shop.clock.t.addYears(-6);
        QCOMPARE(shop.auth->lockedSeconds(shop.cashierId), 900);
        shop.clock.t = shop.clock.t.addSecs(600);
        QCOMPARE(shop.auth->lockedSeconds(shop.cashierId), 300);
        shop.reopenDb();
        shop.clock.t = shop.clock.t.addSecs(300);
        QCOMPARE(shop.auth->lockedSeconds(shop.cashierId), 0);
        QVERIFY(shop.auth->login(shop.cashierId, u"5678"_s).ok());
    }

    void pinPemilikDiKasir_ikutTerkunci()
    {
        Shop shop;
        for (int i = 0; i < 3; ++i)
            QVERIFY(!shop.auth->verifyOwner(u"0000"_s).ok());
        QVERIFY(!shop.auth->login(shop.ownerId, u"0000"_s).ok());
        QCOMPARE(shop.auth->verifyOwner(u"0000"_s).error().code, ErrorCode::PinLocked);
        QCOMPARE(shop.auth->login(shop.ownerId, u"1234"_s).error().code, ErrorCode::PinLocked);
    }

    void pemulihan_menggantiPinDanKode()
    {
        Shop shop;
        static const QRegularExpression shape(u"^[A-HJ-NP-Z2-9]{4}(-[A-HJ-NP-Z2-9]{4}){2}$"_s);
        QVERIFY2(shape.match(shop.recoveryCode).hasMatch(), qPrintable(shop.recoveryCode));

        QCOMPARE(shop.auth->resetOwnerPin(u"AAAA-AAAA-AAAA"_s, u"4321"_s).error().code, ErrorCode::WrongRecoveryCode);
        QCOMPARE(shop.auth->resetOwnerPin(shop.recoveryCode, u"12"_s).error().code, ErrorCode::InvalidPin);

        const auto typed = u" "_s + shop.recoveryCode.toLower().remove(u'-') + u" "_s;
        const auto renewed = shop.auth->resetOwnerPin(typed, u"4321"_s);
        QVERIFY(renewed.ok());
        QVERIFY(renewed.value() != shop.recoveryCode);
        QVERIFY(!shop.auth->login(shop.ownerId, u"1234"_s).ok());
        QVERIFY(shop.auth->login(shop.ownerId, u"4321"_s).ok());
        QCOMPARE(shop.auth->resetOwnerPin(shop.recoveryCode, u"9999"_s).error().code, ErrorCode::WrongRecoveryCode);
        QVERIFY(shop.auth->resetOwnerPin(renewed.value(), u"9999"_s).ok());
    }

    void pemulihan_membukaKunciPemilik()
    {
        Shop shop;
        for (int i = 0; i < 5; ++i)
            QVERIFY(!shop.auth->login(shop.ownerId, u"0000"_s).ok());
        QVERIFY(shop.auth->resetOwnerPin(shop.recoveryCode, u"4321"_s).ok());
        QVERIFY(shop.auth->login(shop.ownerId, u"4321"_s).ok());
    }

    void kodePemulihan_jugaDibatasi()
    {
        Shop shop;
        for (int i = 0; i < 4; ++i)
            QCOMPARE(shop.auth->resetOwnerPin(u"AAAA"_s, u"4321"_s).error().code, ErrorCode::WrongRecoveryCode);
        QCOMPARE(shop.auth->resetOwnerPin(u"AAAA"_s, u"4321"_s).error().code, ErrorCode::PinLocked);
        QCOMPARE(shop.auth->resetOwnerPin(shop.recoveryCode, u"4321"_s).error().code, ErrorCode::PinLocked);
        shop.clock.t = shop.clock.t.addSecs(30);
        QVERIFY(shop.auth->resetOwnerPin(shop.recoveryCode, u"4321"_s).ok());
    }

    void kodeBaru_dariPengaturan()
    {
        Shop shop;
        QCOMPARE(shop.auth->renewRecoveryCode(shop.cashier()).error().code, ErrorCode::NeedsOwner);
        const auto code = shop.auth->renewRecoveryCode(shop.owner());
        QVERIFY(code.ok());
        QVERIFY(!shop.auth->resetOwnerPin(shop.recoveryCode, u"4321"_s).ok());
        QVERIFY(shop.auth->resetOwnerPin(code.value(), u"4321"_s).ok());
    }

    void kodeDisiapkanDulu_dipakaiSaatPemilikDibuat()
    {
        TestShop empty;
        AuthService auth(*empty.db, empty.clock, 1000);
        const auto code = AuthService::newRecoveryCode();
        QCOMPARE(auth.createOwner(u"Bu Siti"_s, u"1234"_s, code).value(), code);
        QVERIFY(auth.resetOwnerPin(code, u"4321"_s).ok());
    }

    void satuPemilik()
    {
        Shop shop;
        QVERIFY(shop.auth->hasOwner());
        QCOMPARE(shop.auth->createOwner(u"Lain"_s, u"1111"_s).error().code, ErrorCode::OwnerExists);
        TestShop empty;
        QVERIFY(!AuthService(*empty.db, empty.clock, 1000).hasOwner());
    }

    void kasirNonaktif_tidakBisaMasuk()
    {
        Shop shop;
        QVERIFY(shop.auth->setActive(shop.cashierId, false, shop.owner()).ok());
        QCOMPARE(shop.auth->login(shop.cashierId, u"5678"_s).error().code, ErrorCode::UserInactive);
        QCOMPARE(shop.auth->users().size(), 1);
        QCOMPARE(shop.auth->users(true).size(), 2);
        QVERIFY(shop.auth->setActive(shop.cashierId, true, shop.owner()).ok());
        QVERIFY(shop.auth->login(shop.cashierId, u"5678"_s).ok());
        QVERIFY(!shop.auth->setActive(shop.ownerId, false, shop.owner()).ok()); // Pemilik selalu aktif
    }

    void daftar_kasirDuluPemilikTerakhir()
    {
        Shop shop;
        QVERIFY(shop.auth->addCashier(u"Dewi"_s, u"1111"_s, shop.owner()).ok());
        QStringList names;
        for (const auto &user : shop.auth->users())
            names << user.name;
        QCOMPARE(names, (QStringList{u"Dewi"_s, u"Rina"_s, u"Bu Siti"_s}));
    }

    void izin_hanyaPemilik()
    {
        Shop shop;
        QVERIFY(shop.auth->allowed(shop.owner()));
        QVERIFY(shop.auth->allowed(shop.approvedByOwner()));
        QVERIFY(!shop.auth->allowed(shop.cashier()));
        QVERIFY(!shop.auth->allowed({shop.cashierId, shop.cashierId}));
        QVERIFY(!shop.auth->allowed({}));
    }

    void hanyaPemilikMengaturPengguna()
    {
        Shop shop;
        QCOMPARE(shop.auth->addCashier(u"Dewi"_s, u"1111"_s, shop.cashier()).error().code, ErrorCode::NeedsOwner);
        QCOMPARE(shop.auth->setActive(shop.cashierId, false, shop.cashier()).error().code, ErrorCode::NeedsOwner);
        QCOMPARE(shop.auth->changePin(shop.cashierId, u"1111"_s, shop.cashier()).error().code, ErrorCode::NeedsOwner);
    }

    void gantiPin_membukaKunciDanTercatat()
    {
        Shop shop;
        for (int i = 0; i < 5; ++i)
            QVERIFY(!shop.auth->login(shop.cashierId, u"0000"_s).ok());
        QVERIFY(shop.auth->changePin(shop.cashierId, u"246810"_s, shop.owner()).ok());
        QVERIFY(shop.auth->login(shop.cashierId, u"246810"_s).ok());
        Query q(*shop.db, u"SELECT user_id, detail FROM audit_log WHERE action = 'pin'"_s);
        QVERIFY(q.next());
        QCOMPARE(q.i64(0), shop.ownerId);
        QVERIFY(q.text(1).contains(u"Rina"_s));
        QVERIFY(!q.text(1).contains(u"246810"_s));
    }
};

QTEST_GUILESS_MAIN(TstAuth)
#include "tst_auth.moc"
