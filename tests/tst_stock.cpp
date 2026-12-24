#include "support.h"

#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

class TstStock : public QObject
{
    Q_OBJECT
private slots:
    void contohMockup_semuaCocok()
    {
        Shop shop;
        shop.seedMockItems();
        QCOMPARE(shop.ids.size(), 24);
        QCOMPARE(shop.state("mi").qty, 96000);
        QCOMPARE(shop.state("mi").value, 283200);
        QCOMPARE(shop.state("telur").qty, 12500);
        QCOMPARE(shop.state("es").qty, 0);
        QCOMPARE(shop.state("es").lastUnitCost, 600);
        QCOMPARE(shop.catalog->item(shop.id("beras"))->averageCost, 13200);
        QVERIFY(shop.catalog->findBarcode(u"8990000001280"_s)); // barcode Mi goreng di mockup
        QCOMPARE(shop.verifyAll(), QString());
    }

    void barangMasuk_perDus()
    {
        Shop shop;
        shop.seedMockItems();
        QVERIFY(shop.stock->correctTo(shop.id("mi"), 35000, CorrectionReason::Lost, {}, {}, shop.owner()).ok());
        QCOMPARE(shop.state("mi").value, 103250);
        QVERIFY(shop.stock->receive(shop.id("mi"), shop.unit("mi", u"dus"_s), 2000, 236000, shop.owner()).ok());
        QCOMPARE(shop.state("mi").qty, 115000);
        QCOMPARE(shop.state("mi").value, 339250);
        const auto m = shop.stock->history({shop.id("mi")}).first();
        QCOMPARE(m.kind, MoveKind::In);
        QCOMPARE(m.itemName, u"Mi goreng instan"_s);
        QCOMPARE(m.qty, 80000);
        QCOMPARE(m.value, 236000);
        QCOMPARE(m.balance, 115000);
        QCOMPARE(m.userName, u"Bu Siti"_s);
        QCOMPARE(m.approvedByName, QString());
        QCOMPARE(m.at, shop.clock.now());
        QCOMPARE(shop.verifyAll(), QString());
    }

    void barangMasuk_isianSalah()
    {
        Shop shop;
        shop.seedMockItems();
        const auto code = [&](const char *key, const QString &unit, Milli qty, Rupiah cost) {
            const auto r = shop.stock->receive(shop.id(key), shop.unit(key, unit), qty, cost, shop.owner());
            return r.ok() ? ErrorCode::Count : r.error().code;
        };
        QCOMPARE(code("mi", {}, 0, 1000), ErrorCode::InvalidQty);
        QCOMPARE(code("mi", {}, -1000, 1000), ErrorCode::InvalidQty);
        QCOMPARE(code("mi", {}, 1500, 1000), ErrorCode::InvalidQty);         // 1,5 pcs
        QCOMPARE(code("beras", u"karung"_s, 500, 1000), ErrorCode::InvalidQty); // setengah karung
        QCOMPARE(code("mi", {}, 1000, -1), ErrorCode::CostRequired);
        QCOMPARE(code("beras", {}, 1500, 20000), ErrorCode::Count); // 1,5 kg boleh
        QCOMPARE(code("beras", u"karung"_s, 1000, 330000), ErrorCode::Count);
        QCOMPARE(shop.state("beras").qty, 48000 + 1500 + 25000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    // Modal disalin ke setiap penjualan berikutnya, jadi angka yang mustahil ditolak.
    void modalPerSatuan_adaBatasnya()
    {
        Shop shop;
        const auto mi = shop.addItem(u"Mi"_s, 3500), kapas = shop.addItem(u"Kapas"_s, 1000);
        const auto unit = shop.catalog->item(mi)->base().id;
        const auto barcode = shop.stock->receive(mi, unit, 2000, 899'000'000'128, shop.owner()); // barcode di isian harga beli
        QVERIFY(!barcode.ok());
        QCOMPARE(errorText(barcode.error()), u"Harga modal paling besar 999.999.999 per satuan."_s);
        QVERIFY(!shop.stock->previewReceive(mi, unit, 2000, 899'000'000'128));
        QVERIFY(!shop.stock->receive(mi, unit, 2000, 2 * kMaxPrice + 1, shop.owner()).ok());
        QVERIFY(!shop.stock->correctTo(kapas, 5000, CorrectionReason::Miscount, {}, kMaxPrice + 1, shop.owner()).ok());
        QCOMPARE(shop.catalog->item(mi)->stockQty, 0);
        QCOMPARE(shop.catalog->item(kapas)->stockQty, 0);
        QVERIFY(shop.stock->receive(mi, unit, 2000, 2 * kMaxPrice, shop.owner()).ok());
        QVERIFY(shop.stock->correctTo(kapas, 5000, CorrectionReason::Miscount, {}, kMaxPrice, shop.owner()).ok());
        QCOMPARE(shop.verifyAll(), QString());
    }

    void barangGratis_menurunkanRataRata()
    {
        Shop shop;
        shop.seedMockItems();
        QVERIFY(shop.stock->receive(shop.id("mi"), shop.unit("mi"), 96000, 0, shop.owner()).ok());
        QCOMPARE(shop.catalog->item(shop.id("mi"))->averageCost, 1475);
    }

    void koreksiTurun()
    {
        Shop shop;
        shop.seedMockItems();
        QVERIFY(shop.stock->correctTo(shop.id("mi"), 90000, CorrectionReason::Damaged, u""_s, {}, shop.owner()).ok());
        const auto m = shop.stock->history({shop.id("mi")}).first();
        QCOMPARE(m.kind, MoveKind::Correction);
        QCOMPARE(m.qty, -6000);
        QCOMPARE(m.value, -17700);
        QCOMPARE(m.balance, 90000);
        QCOMPARE(m.reason, std::optional(CorrectionReason::Damaged));
        QCOMPARE(shop.verifyAll(), QString());
    }

    void koreksiNaik_dariNol()
    {
        Shop shop;
        shop.seedMockItems();
        QVERIFY(shop.stock->correctTo(shop.id("es"), 20000, CorrectionReason::Miscount, {}, {}, shop.owner()).ok());
        QCOMPARE(shop.state("es").value, 12000);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void koreksiNaik_belumPernahPunyaModal()
    {
        Shop shop;
        const auto baru = shop.addItem(u"Kapas"_s, 1000);
        QCOMPARE(shop.stock->correctTo(baru, 5000, CorrectionReason::Miscount, {}, {}, shop.owner()).error().code,
                 ErrorCode::CostRequired);
        QVERIFY(shop.stock->correctTo(baru, 5000, CorrectionReason::Miscount, {}, 500, shop.owner()).ok());
        QCOMPARE(shop.catalog->item(baru)->averageCost, 500);
        QCOMPARE(shop.verifyAll(), QString());
    }

    void koreksi_isianSalah()
    {
        Shop shop;
        shop.seedMockItems();
        const auto code = [&](const char *key, Milli actual, CorrectionReason reason, const QString &note = {}) {
            const auto r = shop.stock->correctTo(shop.id(key), actual, reason, note, {}, shop.owner());
            return r.ok() ? ErrorCode::Count : r.error().code;
        };
        QCOMPARE(code("mi", 96000, CorrectionReason::Lost), ErrorCode::NothingToChange);
        QCOMPARE(code("mi", 90000, CorrectionReason::Other), ErrorCode::NoteRequired);
        QCOMPARE(code("mi", 90000, CorrectionReason::Other, u"   "_s), ErrorCode::NoteRequired);
        QCOMPARE(code("mi", 1500, CorrectionReason::Lost), ErrorCode::InvalidQty);
        QCOMPARE(code("mi", -1000, CorrectionReason::Lost), ErrorCode::InvalidQty);
        QCOMPARE(code("telur", 12250, CorrectionReason::Lost), ErrorCode::Count); // 12,25 kg boleh
        QCOMPARE(code("mi", 90000, CorrectionReason::Other, u"Diberikan ke tetangga"_s), ErrorCode::Count);
        QCOMPARE(shop.stock->history({shop.id("mi")}).first().note, u"Diberikan ke tetangga"_s);
    }

    void kasirPerluIzin()
    {
        Shop shop;
        shop.seedMockItems();
        QCOMPARE(shop.stock->receive(shop.id("mi"), shop.unit("mi"), 1000, 2950, shop.cashier()).error().code,
                 ErrorCode::NeedsOwner);
        QCOMPARE(shop.stock->correctTo(shop.id("es"), 20000, CorrectionReason::Miscount, {}, {}, shop.cashier()).error().code,
                 ErrorCode::NeedsOwner);
        QVERIFY(shop.stock->correctTo(shop.id("es"), 20000, CorrectionReason::Miscount, {}, {}, shop.approvedByOwner()).ok());
        const auto m = shop.stock->history({shop.id("es")}).first();
        QCOMPARE(m.userName, u"Rina"_s);
        QCOMPARE(m.approvedByName, u"Bu Siti"_s);
    }

    void barangArsip_tidakBisaMasuk()
    {
        Shop shop;
        shop.seedMockItems();
        const auto mi = shop.unit("mi");
        QVERIFY(shop.catalog->setArchived(shop.id("mi"), true, shop.owner()).ok());
        QCOMPARE(shop.stock->receive(shop.id("mi"), mi, 1000, 2950, shop.owner()).error().code, ErrorCode::ItemArchived);
    }

    void ambilMelebihiStok_ditolak()
    {
        Shop shop;
        shop.seedMockItems();
        Transaction t(*shop.db);
        const auto r = applyMove(*shop.db, shop.clock, {shop.id("mi"), MoveKind::Sale, -97000}, shop.cashier());
        QVERIFY(!r.ok());
        QCOMPARE(r.error().code, ErrorCode::OutOfStock);
        QCOMPARE(r.error().args, (QStringList{u"Mi goreng instan"_s, u"96 pcs"_s}));
        const auto good = applyMove(*shop.db, shop.clock, {shop.id("mi"), MoveKind::Sale, -5000}, shop.cashier());
        QCOMPARE(good.value(), 14750); // modal yang keluar
    }

    void perkiraan_samaDenganHasilnya()
    {
        Shop shop;
        shop.seedMockItems();
        const auto mi = shop.id("mi");
        const auto dus = shop.unit("mi", u"dus"_s);
        for (const Rupiah cost : {236'000, 248'000, 0, 777'777}) {
            const auto expected = shop.stock->previewReceive(mi, dus, 2000, cost);
            QVERIFY(expected.has_value());
            QVERIFY(shop.stock->receive(mi, dus, 2000, cost, shop.owner()).ok());
            const auto item = shop.catalog->item(mi);
            QCOMPARE(expected->stockQty, item->stockQty);
            QCOMPARE(expected->averageCost, item->averageCost);
        }
        QVERIFY(!shop.stock->previewReceive(mi, dus, 500, 1000));     // setengah dus
        QVERIFY(!shop.stock->previewReceive(mi, dus, 0, 1000));
        QVERIFY(!shop.stock->previewReceive(mi, 999'999, 1000, 1000)); // satuan yang tidak ada
    }

    void riwayat_cariNamaBarang()
    {
        Shop shop;
        shop.seedMockItems();
        const auto names = [&](const QString &text) {
            MoveFilter filter;
            filter.text = text;
            QStringList list;
            for (const auto &m : shop.stock->history(filter))
                list << m.itemName;
            return list;
        };
        QCOMPARE(names(u"TELUR"_s), QStringList{u"Telur ayam"_s});
        QCOMPARE(names(u"mi  goreng"_s), QStringList{u"Mi goreng instan"_s});
        QCOMPARE(names(u"%"_s), QStringList());
        QCOMPARE(names({}).size(), 25);
    }

    void riwayat_saringanDanUrutan()
    {
        Shop shop;
        shop.seedMockItems();
        shop.clock.t = at("2026-12-24T08:00:00");
        QVERIFY(shop.stock->receive(shop.id("mi"), shop.unit("mi"), 1000, 2950, shop.owner()).ok());
        shop.clock.t = at("2026-12-25T08:00:00");
        QVERIFY(shop.stock->correctTo(shop.id("mi"), 90000, CorrectionReason::Lost, {}, {}, shop.owner()).ok());

        const auto all = shop.stock->history({shop.id("mi")});
        QCOMPARE(all.size(), 3);
        QCOMPARE(all[0].kind, MoveKind::Correction); // terbaru dulu
        QCOMPARE(shop.stock->history({shop.id("mi"), MoveKind::In}).size(), 2);
        MoveFilter day;
        day.fromDay = day.toDay = u"2026-12-24"_s;
        QCOMPARE(shop.stock->history(day).size(), 1);
        QCOMPARE(shop.stock->history({}, 10).size(), 10);
        QCOMPARE(shop.stock->history({}, 10, 20).size(), 7); // 24 barang masuk + 1 koreksi es + 2 di atas = 27
    }
};

QTEST_GUILESS_MAIN(TstStock)
#include "tst_stock.moc"
