#include "core/catalog.h"
#include "support.h"

#include <QTest>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

QStringList names(const QList<Item> &items)
{
    QStringList list;
    for (const auto &item : items)
        list << item.name;
    return list;
}

ItemDraft draftOf(const Item &item)
{
    return {item.id, item.name, item.categoryId, item.kind, item.lowQty, item.units};
}

// Tandai barang sudah punya riwayat stok, tanpa layanan stok.
void giveHistory(Shop &shop, qint64 item)
{
    Query q(*shop.db,
            u"INSERT INTO stock_moves(item_id, at, day, kind, qty, value, balance_qty, balance_value, user_id)"
            " VALUES (?, 0, '2026-12-23', 0, 1000, 1, 1000, 1, ?)"_s,
            {item, shop.ownerId});
    QVERIFY(q.ok());
}

} // namespace

class TstCatalog : public QObject
{
    Q_OBJECT
private slots:
    void simpan_pcsDanDus()
    {
        Shop shop;
        ItemDraft draft;
        draft.name = u"  Mi   goreng instan "_s;
        draft.categoryId = shop.category(u"Sembako"_s);
        draft.lowQty = 40000;
        draft.units = {{0, u"pcs"_s, 1000, true, 3500, u"8990000001280"_s}, {0, u"dus"_s, 40000, false, 128000, u"18990000001287"_s}};
        const auto id = shop.catalog->saveItem(draft, shop.owner());
        QVERIFY(id.ok());

        const auto item = shop.catalog->item(id.value());
        QVERIFY(item);
        QCOMPARE(item->name, u"Mi goreng instan"_s);
        QCOMPARE(item->kind, SellKind::Count);
        QCOMPARE(item->lowQty, 40000);
        QCOMPARE(item->stockQty, 0);
        QCOMPARE(item->hasCost, false);
        QCOMPARE(item->hasHistory, false);
        QCOMPARE(item->units.size(), 2);
        QCOMPARE(item->base().name, u"pcs"_s);
        QCOMPARE(item->base().price, 3500);
        QCOMPARE(item->units[1].name, u"dus"_s);
        QCOMPARE(item->units[1].factor, 40000);

        const auto pcs = shop.catalog->findBarcode(u"8990000001280"_s);
        const auto dus = shop.catalog->findBarcode(u"18990000001287"_s);
        QVERIFY(pcs && dus);
        QCOMPARE(pcs->itemId, id.value());
        QCOMPARE(pcs->unitId, item->units[0].id);
        QCOMPARE(dus->unitId, item->units[1].id);
        QVERIFY(!shop.catalog->findBarcode(u"123"_s));
        QVERIFY(!shop.catalog->findBarcode(u""_s));
    }

    void barcode_nolDepanDanUpc()
    {
        Shop shop;
        const auto teh = shop.addItem(u"Teh"_s, 4000, u"0899000000135"_s);
        const auto susu = shop.addItem(u"Susu"_s, 2000, u"712345678904"_s);
        for (const auto &code : {u"0899000000135"_s, u"899000000135"_s, u" 0899000000135 "_s, u"0899 0000 00135"_s}) {
            const auto hit = shop.catalog->findBarcode(code);
            QVERIFY2(hit, qPrintable(code));
            QCOMPARE(hit->itemId, teh);
        }
        QVERIFY(shop.catalog->findBarcode(u"0712345678904"_s));
        QCOMPARE(shop.catalog->findBarcode(u"0712345678904"_s)->itemId, susu);
        QVERIFY(!shop.catalog->findBarcode(u"99000000135"_s));
        QVERIFY(!shop.catalog->findBarcode(u"00899000000135"_s));
    }

    void barcodeKembar_ditolak()
    {
        Shop shop;
        shop.addItem(u"Teh"_s, 4000, u"0899000000135"_s);
        ItemDraft draft{{}, u"Kopi"_s, shop.category(u"Minuman"_s), SellKind::Count, 0, {{0, u"pcs"_s, 1000, true, 1000, {}}}};
        for (const auto &code : {u"0899000000135"_s, u"899000000135"_s}) {
            draft.units[0].barcode = code;
            const auto r = shop.catalog->saveItem(draft, shop.owner());
            QVERIFY(!r.ok());
            QCOMPARE(r.error().code, ErrorCode::BarcodeTaken);
            QCOMPARE(r.error().args, QStringList{u"Teh"_s});
        }
        // Kembar di dalam barang yang sama.
        draft.units = {{0, u"pcs"_s, 1000, true, 1000, u"555"_s}, {0, u"dus"_s, 10000, false, 9000, u"555"_s}};
        QCOMPARE(shop.catalog->saveItem(draft, shop.owner()).error().code, ErrorCode::BarcodeTaken);
        // Menyimpan ulang barangnya sendiri tidak dianggap kembar.
        const auto teh = shop.catalog->findBarcode(u"0899000000135"_s)->itemId;
        QVERIFY(shop.catalog->saveItem(draftOf(*shop.catalog->item(teh)), shop.owner()).ok());
    }

    void barcodeArsip_bolehDipakaiLagi()
    {
        Shop shop;
        const auto lama = shop.addItem(u"Teh"_s, 4000, u"111"_s);
        QVERIFY(shop.catalog->setArchived(lama, true, shop.owner()).ok());
        const auto arsip = shop.catalog->findBarcode(u"111"_s);
        QVERIFY(arsip && arsip->archived);

        const auto baru = shop.addItem(u"Teh baru"_s, 4500, u"111"_s);
        QCOMPARE(shop.catalog->findBarcode(u"111"_s)->itemId, baru); // yang aktif didahulukan
        QCOMPARE(shop.catalog->findBarcode(u"111"_s)->archived, false);
        const auto r = shop.catalog->setArchived(lama, false, shop.owner());
        QVERIFY(!r.ok());
        QCOMPARE(r.error().code, ErrorCode::BarcodeTaken);
    }

    void namaArsip_bolehDipakaiLagi()
    {
        Shop shop;
        const auto lama = shop.addItem(u"Teh"_s, 4000);
        QVERIFY(shop.catalog->setArchived(lama, true, shop.owner()).ok());
        shop.addItem(u"teh"_s, 4500);
        QCOMPARE(shop.catalog->setArchived(lama, false, shop.owner()).error().code, ErrorCode::NameTaken);
    }

    void isianWajib()
    {
        Shop shop;
        shop.addItem(u"Teh botol"_s, 4000);
        const ItemDraft good{{}, u"Kopi"_s, shop.category(u"Minuman"_s), SellKind::Count, 0, {{0, u"pcs"_s, 1000, true, 1000, {}}}};
        const auto code = [&](const std::function<void(ItemDraft &)> &spoil) {
            ItemDraft d = good;
            spoil(d);
            const auto r = shop.catalog->saveItem(d, shop.owner());
            return r.ok() ? ErrorCode::Count : r.error().code;
        };
        QCOMPARE(code([](auto &d) { d.name = u"   "_s; }), ErrorCode::NameRequired);
        QCOMPARE(code([](auto &d) { d.name = u"TEH  botol"_s; }), ErrorCode::NameTaken);
        QCOMPARE(code([](auto &d) { d.units[0].name.clear(); }), ErrorCode::NameRequired);
        QCOMPARE(code([](auto &d) { d.units[0].price = 0; }), ErrorCode::PriceRequired);
        QCOMPARE(code([](auto &d) { d.units[0].price = -5; }), ErrorCode::PriceRequired);
        QCOMPARE(code([](auto &d) { d.units[0].price = 1'000'000'000; }), ErrorCode::PriceTooHigh);
        QCOMPARE(code([](auto &d) { d.units << ItemUnit{0, u"dus"_s, 40500, false, 9000, {}}; }), ErrorCode::InvalidQty);
        QCOMPARE(code([](auto &d) { d.units << ItemUnit{0, u"dus"_s, 1000, false, 9000, {}}; }), ErrorCode::InvalidQty);
        QCOMPARE(code([](auto &d) { d.units << ItemUnit{0, u"PCS"_s, 40000, false, 9000, {}}; }), ErrorCode::NameTaken);
        QCOMPARE(code([](auto &d) { d.lowQty = -1; }), ErrorCode::InvalidQty);
        QCOMPARE(code([](auto &d) { d.units[0].price = 999'999'999; }), ErrorCode::Count);
        QCOMPARE(shop.number(u"SELECT count(*) FROM items"_s), 2);
    }

    void kemasanDihapus_hanyaNonaktif()
    {
        Shop shop;
        ItemDraft draft{{}, u"Mi"_s, shop.category(u"Sembako"_s), SellKind::Count, 0,
                        {{0, u"pcs"_s, 1000, true, 3500, {}}, {0, u"dus"_s, 40000, false, 128000, u"222"_s}}};
        const auto id = shop.catalog->saveItem(draft, shop.owner()).value();
        auto changed = draftOf(*shop.catalog->item(id));
        changed.units.removeLast();
        QVERIFY(shop.catalog->saveItem(changed, shop.owner()).ok());
        QCOMPARE(shop.catalog->item(id)->units.size(), 1);
        QVERIFY(!shop.catalog->findBarcode(u"222"_s));
        QCOMPARE(shop.number(u"SELECT count(*) FROM item_units"_s), 2);
    }

    void riwayatStok_mengunciCaraJual()
    {
        Shop shop;
        const auto beras = shop.addItem(u"Beras"_s, 15000, {}, SellKind::Weight, u"kg"_s);
        auto draft = draftOf(*shop.catalog->item(beras));
        draft.units[0].name = u"gram"_s;
        QVERIFY(shop.catalog->saveItem(draft, shop.owner()).ok()); // belum ada riwayat
        giveHistory(shop, beras);
        QVERIFY(shop.catalog->item(beras)->hasHistory);
        draft.units[0].name = u"kg"_s;
        QCOMPARE(shop.catalog->saveItem(draft, shop.owner()).error().code, ErrorCode::KindLocked);
        draft.units[0].name = u"gram"_s;
        draft.kind = SellKind::Count;
        QCOMPARE(shop.catalog->saveItem(draft, shop.owner()).error().code, ErrorCode::KindLocked);

        const auto mi = shop.addItem(u"Mi"_s, 3500);
        giveHistory(shop, mi);
        auto rename = draftOf(*shop.catalog->item(mi));
        rename.units[0].name = u"bungkus"_s;
        QVERIFY(shop.catalog->saveItem(rename, shop.owner()).ok());
        QCOMPARE(shop.catalog->item(mi)->base().name, u"bungkus"_s);
    }

    void gantiHarga_tercatat()
    {
        Shop shop;
        const auto id = shop.addItem(u"Mi"_s, 3500);
        auto draft = draftOf(*shop.catalog->item(id));
        QVERIFY(shop.catalog->saveItem(draft, shop.owner()).ok());
        QCOMPARE(shop.number(u"SELECT count(*) FROM audit_log WHERE action = 'price'"_s), 0); // harga tidak berubah
        draft.units[0].price = 4000;
        QVERIFY(shop.catalog->saveItem(draft, shop.owner()).ok());
        Query q(*shop.db, u"SELECT detail FROM audit_log WHERE action = 'price'"_s);
        QVERIFY(q.next());
        for (const auto &part : {u"\"old\":3500"_s, u"\"new\":4000"_s, u"\"item\":\"Mi\""_s, u"\"unit\":\"pcs\""_s})
            QVERIFY2(q.text(0).contains(part), qPrintable(q.text(0)));
    }

    void arsip_tercatatDanHilangDariPencarian()
    {
        Shop shop;
        const auto id = shop.addItem(u"Mi"_s, 3500);
        QVERIFY(shop.catalog->setArchived(id, true, shop.owner()).ok());
        QVERIFY(shop.catalog->search(u"mi"_s, {}).isEmpty());
        QVERIFY(shop.catalog->frequent().isEmpty());
        QCOMPARE(names(shop.catalog->list(ItemFilter::Archived, {})), QStringList{u"Mi"_s});
        QVERIFY(shop.catalog->list(ItemFilter::All, {}).isEmpty());
        QVERIFY(shop.catalog->setArchived(id, false, shop.owner()).ok());
        QCOMPARE(names(shop.catalog->search(u"mi"_s, {})), QStringList{u"Mi"_s});
        QCOMPARE(shop.number(u"SELECT count(*) FROM audit_log WHERE action = 'archive'"_s), 1);
        QCOMPARE(shop.number(u"SELECT count(*) FROM audit_log WHERE action = 'unarchive'"_s), 1);
    }

    void cari_katakataAneh()
    {
        Shop shop;
        for (const auto &name : {u"Diskon 100% Kapas"_s, u"Kapas_Putih"_s, u"Mbak's & Co"_s, u"Kapas \"Super\""_s, u"Teh"_s})
            shop.addItem(name, 1000);
        shop.addItem(u"Ñandú"_s, 1000, u"8991234567890"_s);
        const auto find = [&](const QString &text) { return names(shop.catalog->search(text, {})); };
        QCOMPARE(find(u"%"_s), QStringList{u"Diskon 100% Kapas"_s});
        QCOMPARE(find(u"_"_s), QStringList{u"Kapas_Putih"_s});
        QCOMPARE(find(u"co MBAK"_s), QStringList{u"Mbak's & Co"_s});
        QCOMPARE(find(u"\"super"_s), QStringList{u"Kapas \"Super\""_s});
        QCOMPARE(find(u"ñANDÚ"_s), QStringList{u"Ñandú"_s});
        QCOMPARE(find(u"4567"_s), QStringList{u"Ñandú"_s});
        QCOMPARE(find(u"kapas"_s).size(), 3);
        QCOMPARE(find(u"'; DROP TABLE items; --"_s), QStringList());
        QCOMPARE(find(u"   "_s).size(), 6);
        QCOMPARE(shop.catalog->search({}, {}, 2).size(), 2);
    }

    void cari_menurutKategori()
    {
        Shop shop;
        const auto teh = shop.addItem(u"Teh"_s, 4000);
        shop.addItem(u"Beras"_s, 15000);
        auto draft = draftOf(*shop.catalog->item(teh));
        draft.categoryId = shop.category(u"Minuman"_s);
        QVERIFY(shop.catalog->saveItem(draft, shop.owner()).ok());
        QCOMPARE(names(shop.catalog->search({}, shop.category(u"Minuman"_s))), QStringList{u"Teh"_s});
        QCOMPARE(names(shop.catalog->search({}, {})), (QStringList{u"Beras"_s, u"Teh"_s}));
    }

    void seringDibeli_tokoBaru()
    {
        Shop shop;
        shop.addItem(u"Zebra"_s, 1000);
        shop.addItem(u"Apel"_s, 1000, u"1"_s);
        shop.addItem(u"Beras"_s, 1000);
        QCOMPARE(names(shop.catalog->frequent()), (QStringList{u"Beras"_s, u"Zebra"_s, u"Apel"_s}));
        for (int i = 0; i < 20; ++i)
            shop.addItem(u"Barang %1"_s.arg(i), 1000);
        QCOMPARE(shop.catalog->frequent().size(), 16);
    }

    void menipis_termasukHabis()
    {
        Shop shop;
        const auto make = [&](const QString &name, Milli stock, Milli low) {
            const auto id = shop.addItem(name, 1000);
            QVERIFY(Query(*shop.db, u"UPDATE items SET stock_qty = ?, low_qty = ? WHERE id = ?"_s, {stock, low, id}).ok());
        };
        make(u"Pas"_s, 40000, 40000);
        make(u"Nol"_s, 0, 40000);
        make(u"Aman"_s, 41000, 40000);
        make(u"Nol tanpa pengingat"_s, 0, 0);
        QCOMPARE(names(shop.catalog->list(ItemFilter::Low, {})), (QStringList{u"Nol"_s, u"Pas"_s}));
        QCOMPARE(names(shop.catalog->list(ItemFilter::Out, {})), (QStringList{u"Nol"_s, u"Nol tanpa pengingat"_s}));
        QCOMPARE(names(shop.catalog->list(ItemFilter::Low, u"pas"_s)), QStringList{u"Pas"_s});
        QCOMPARE(shop.catalog->lowCount(), 2);
    }

    void kategori_tambahUbahHapus()
    {
        Shop shop;
        QCOMPARE(shop.catalog->categories().size(), 5);
        QCOMPARE(shop.catalog->categories()[0].name, u"Sembako"_s);
        QCOMPARE(shop.catalog->categories()[4].color, 4);
        const auto rokok = shop.catalog->saveCategory({0, u" Rokok "_s, 6, 9}, shop.owner());
        QVERIFY(rokok.ok());
        QCOMPARE(shop.catalog->categories().last().name, u"Rokok"_s);
        QCOMPARE(shop.catalog->saveCategory({0, u"rokok"_s, 6, 9}, shop.owner()).error().code, ErrorCode::NameTaken);
        QCOMPARE(shop.catalog->saveCategory({0, u" "_s, 6, 9}, shop.owner()).error().code, ErrorCode::NameRequired);
        QVERIFY(shop.catalog->saveCategory({rokok.value(), u"Tembakau"_s, 7, 9}, shop.owner()).ok());
        QCOMPARE(shop.catalog->categories().last().color, 7);
        QVERIFY(shop.catalog->removeCategory(rokok.value(), shop.owner()).ok());
        QCOMPARE(shop.catalog->categories().size(), 5);
    }

    void kategoriDipakai_tidakBisaDihapus()
    {
        Shop shop;
        const auto mi = shop.addItem(u"Mi"_s, 3500);
        const auto r = shop.catalog->removeCategory(shop.category(u"Sembako"_s), shop.owner());
        QCOMPARE(r.error().code, ErrorCode::CategoryInUse);
        QCOMPARE(r.error().args, QStringList{u"1"_s});
        QVERIFY(shop.catalog->setArchived(mi, true, shop.owner()).ok());
        QVERIFY(!shop.catalog->removeCategory(shop.category(u"Sembako"_s), shop.owner()).ok());
    }

    // Tanpa kategori, tidak ada barang yang bisa disimpan.
    void kategoriTerakhir_tidakBisaDihapus()
    {
        Shop shop;
        const auto all = shop.catalog->categories();
        for (qsizetype i = 0; i + 1 < all.size(); ++i)
            QVERIFY(shop.catalog->removeCategory(all[i].id, shop.owner()).ok());
        const auto last = shop.catalog->removeCategory(all.last().id, shop.owner());
        QVERIFY(!last.ok());
        QCOMPARE(errorText(last.error()), u"Sisakan paling sedikit satu kategori."_s);
        QCOMPARE(shop.catalog->categories().size(), 1);
    }

    void kasirTidakBisaMengubah()
    {
        Shop shop;
        const auto mi = shop.addItem(u"Mi"_s, 3500);
        const auto who = shop.cashier();
        QCOMPARE(shop.catalog->saveItem(draftOf(*shop.catalog->item(mi)), who).error().code, ErrorCode::NeedsOwner);
        QCOMPARE(shop.catalog->setArchived(mi, true, who).error().code, ErrorCode::NeedsOwner);
        QCOMPARE(shop.catalog->saveCategory({0, u"X"_s, 0, 0}, who).error().code, ErrorCode::NeedsOwner);
        QCOMPARE(shop.catalog->removeCategory(shop.category(u"Lainnya"_s), who).error().code, ErrorCode::NeedsOwner);
    }
};

QTEST_GUILESS_MAIN(TstCatalog)
#include "tst_catalog.moc"
