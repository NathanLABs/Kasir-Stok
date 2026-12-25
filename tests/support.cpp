#include "support.h"

#include <QRegularExpression>
#include <QTest>

using namespace ks;

QDateTime at(const char *iso)
{
    return QDateTime::fromString(QString::fromLatin1(iso), Qt::ISODate);
}

int runPart(QObject *test, int argc, char **argv)
{
    QStringList arguments;
    for (int i = 0; i < argc; ++i)
        arguments << QString::fromLocal8Bit(argv[i]);
    static const QRegularExpression rx(QStringLiteral("^bagian:(\\d+)/(\\d+)$"));
    if (const auto m = rx.match(arguments.value(1)); m.hasMatch()) {
        QStringList names;
        const auto *meta = test->metaObject();
        for (int i = meta->methodOffset(); i < meta->methodCount(); ++i) {
            const auto method = meta->method(i);
            const auto name = QString::fromLatin1(method.name());
            const bool helper = name.endsWith(QLatin1StringView("_data")) || name == QLatin1StringView("initTestCase")
                || name == QLatin1StringView("cleanupTestCase") || name == QLatin1StringView("init") || name == QLatin1StringView("cleanup");
            if (method.methodType() == QMetaMethod::Slot && method.access() == QMetaMethod::Private && method.parameterCount() == 0 && !helper)
                names << name;
        }
        QStringList chosen{arguments[0]};
        for (qsizetype i = m.captured(1).toInt() - 1; i < names.size(); i += m.captured(2).toInt())
            chosen << names[i];
        if (chosen.size() == 1)
            qFatal("Bagian %s tidak berisi tes", qPrintable(arguments[1]));
        arguments = chosen + arguments.mid(2);
    }
    return QTest::qExec(test, arguments);
}

namespace {
constexpr int kFastRounds = 1000; // hash PIN yang cepat, khusus tes
}

QString OldShop::script()
{
    QFile file(QStringLiteral(KS_SOURCE_DIR "/tests/data/toko-0.1.sql"));
    if (!file.open(QIODevice::ReadOnly))
        qFatal("tests/data/toko-0.1.sql tidak bisa dibaca");
    return QString::fromUtf8(file.readAll());
}

OldShop::OldShop() : path(dir.filePath(QStringLiteral("KasirStok.db")))
{
    // Isinya dibaca seperti migrasi pertama, jadi hasilnya database versi 1 yang sudah berisi.
    const auto made = Database::open(path, {}, {Migration{1, script()}});
    if (!made.ok())
        qFatal("Toko 0.1 tidak bisa dibuat: %s", qPrintable(made.error().detail));
}

TestShop::TestShop()
{
    TestShop::reopenDb();
}

TestShop::~TestShop() = default;

void TestShop::closeDb()
{
    db.reset();
}

void TestShop::reopenDb()
{
    auto opened = Database::open(path());
    if (!opened.ok())
        qFatal("Toko contoh tidak bisa dibuka: %s", qPrintable(opened.error().detail));
    db = opened.take();
}

qint64 TestShop::number(const QString &sql) const
{
    Query q(*db, sql);
    return q.next() ? q.i64(0) : -1;
}

bool TestShop::exec(const QString &sql) const
{
    return Query(*db, sql).ok();
}

Shop::Shop()
{
    Shop::reopenDb();
    auto code = auth->createOwner(QStringLiteral("Bu Siti"), QStringLiteral("1234"));
    if (!code.ok())
        qFatal("Pemilik contoh gagal dibuat");
    recoveryCode = code.value();
    ownerId = number(QStringLiteral("SELECT id FROM users WHERE role = 1"));
    auto rina = auth->addCashier(QStringLiteral("Rina"), QStringLiteral("5678"), owner());
    if (!rina.ok())
        qFatal("Kasir contoh gagal dibuat");
    cashierId = rina.value();
    catalog->seedCategories(defaultCategories());
}

qint64 Shop::category(const QString &name) const
{
    for (const auto &c : catalog->categories()) {
        if (c.name == name)
            return c.id;
    }
    qFatal("Kategori %s tidak ada", qPrintable(name));
    return 0;
}

qint64 Shop::addItem(const QString &name, Rupiah price, const QString &barcode, SellKind kind, const QString &unit)
{
    ItemDraft draft;
    draft.name = name;
    draft.categoryId = category(QStringLiteral("Sembako"));
    draft.kind = kind;
    draft.units = {ItemUnit{0, unit, 1000, true, price, barcode}};
    const auto saved = catalog->saveItem(draft, owner());
    if (!saved.ok())
        qFatal("%s gagal disimpan: %s", qPrintable(name), qPrintable(errorText(saved.error())));
    return saved.value();
}

void Shop::closeDb()
{
    reports.reset();
    returns.reset();
    customers.reset();
    shifts.reset();
    drafts.reset();
    sales.reset();
    settings.reset();
    stock.reset();
    catalog.reset();
    auth.reset();
    TestShop::closeDb();
}

void Shop::reopenDb()
{
    closeDb();
    TestShop::reopenDb();
    auth = std::make_unique<AuthService>(*db, clock, kFastRounds);
    catalog = std::make_unique<CatalogService>(*db, clock, *auth);
    stock = std::make_unique<StockService>(*db, clock, *auth);
    settings = std::make_unique<Settings>(*db);
    sales = std::make_unique<SaleService>(*db, clock, *auth, *settings);
    drafts = std::make_unique<DraftService>(*db, clock);
    shifts = std::make_unique<ShiftService>(*db, clock);
    customers = std::make_unique<CustomerService>(*db, clock, *auth);
    returns = std::make_unique<ReturnService>(*db, clock, *auth);
    reports = std::make_unique<ReportService>(*db);
}

namespace {

struct MockItem
{
    const char *key;
    const char *name;
    const char *category;
    const char *unit;
    Rupiah price;
    Rupiah cost;
    Milli stock;
    Milli low;
    const char *pack = nullptr;
    Milli factor = 0;
    Rupiah packPrice = 0;
};

// Sama dengan daftar barang di mockup.
const MockItem kMockItems[] = {
    {"beras", "Beras ramos", "Sembako", "kg", 15000, 13200, 48000, 20000, "karung", 25000, 360000},
    {"telur", "Telur ayam", "Sembako", "kg", 30000, 27100, 12500, 5000},
    {"gula", "Gula pasir", "Sembako", "kg", 18500, 16900, 20000, 10000},
    {"minyak", "Minyak goreng 1 L", "Sembako", "pcs", 22000, 19800, 18000, 12000, "dus", 12000, 258000},
    {"mi", "Mi goreng instan", "Sembako", "pcs", 3500, 2950, 96000, 40000, "dus", 40000, 128000},
    {"teh", "Teh botol 350 ml", "Minuman", "botol", 4000, 3200, 31000, 24000, "krat", 24000, 90000},
    {"kopi", "Kopi hitam sachet", "Minuman", "renceng", 16000, 14100, 14000, 5000},
    {"air", "Air mineral 600 ml", "Minuman", "botol", 3500, 2400, 4000, 24000, "dus", 24000, 72000},
    {"gas", "Gas 3 kg", "Lainnya", "tabung", 22000, 19500, 7000, 4000},
    {"es", "Es batu", "Lainnya", "bungkus", 1000, 600, 0, 10000},
    {"galon", "Galon isi ulang", "Minuman", "galon", 6000, 4000, 9000, 4000},
    {"kerupuk", "Kerupuk", "Jajanan", "pcs", 1000, 750, 40000, 20000},
    {"wafer", "Wafer cokelat", "Jajanan", "pcs", 2000, 1600, 3000, 12000},
    {"sabun", "Sabun mandi", "Kebersihan", "pcs", 4500, 3700, 22000, 10000},
    {"deterjen", "Deterjen 800 g", "Kebersihan", "pcs", 21000, 18600, 9000, 5000},
    {"korek", "Korek api", "Lainnya", "pcs", 3000, 2200, 25000, 10000},
    {"tepung", "Tepung terigu 1 kg", "Sembako", "pcs", 13000, 11400, 14000, 8000},
    {"garam", "Garam halus", "Sembako", "pcs", 3000, 2300, 22000, 10000},
    {"susu", "Susu kental sachet", "Minuman", "pcs", 2000, 1650, 60000, 20000},
    {"biskuit", "Biskuit kelapa", "Jajanan", "pcs", 8500, 7300, 11000, 6000},
    {"kacang", "Kacang atom", "Jajanan", "pcs", 2500, 2000, 26000, 12000},
    {"sampo", "Sampo sachet", "Kebersihan", "renceng", 11000, 9400, 8000, 4000},
    {"pel", "Pembersih lantai", "Kebersihan", "pcs", 12500, 10700, 6000, 4000},
    {"nyamuk", "Obat nyamuk bakar", "Lainnya", "pcs", 6500, 5400, 12000, 6000},
};

} // namespace

QStringList defaultCategories()
{
    return {QStringLiteral("Sembako"), QStringLiteral("Minuman"), QStringLiteral("Jajanan"), QStringLiteral("Kebersihan"),
            QStringLiteral("Lainnya")};
}

QHash<QString, qint64> seedMockItems(CatalogService &catalog, StockService &stock, const Actor &owner)
{
    QHash<QString, qint64> ids;
    QHash<QString, qint64> categories;
    for (const auto &c : catalog.categories())
        categories.insert(c.name, c.id);
    int index = 0;
    for (const auto &m : kMockItems) {
        const QString unitName = QString::fromLatin1(m.unit);
        const QString key = QString::fromLatin1(m.key);
        // Barang timbangan, galon, es, dan gas tidak punya barcode, seperti di toko.
        const bool plain = unitName == QStringLiteral("kg") || unitName == QStringLiteral("galon")
            || unitName == QStringLiteral("bungkus") || key == QStringLiteral("gas");
        const QString barcode = plain ? QString() : QStringLiteral("899000000%1").arg((100 + index * 7) * 10);
        ++index;
        ItemDraft draft;
        draft.name = QString::fromLatin1(m.name);
        draft.categoryId = categories.value(QString::fromLatin1(m.category));
        draft.kind = unitName == QStringLiteral("kg") ? SellKind::Weight : SellKind::Count;
        draft.lowQty = m.low;
        draft.units = {ItemUnit{0, unitName, 1000, true, m.price, barcode}};
        if (m.pack)
            draft.units << ItemUnit{0, QString::fromLatin1(m.pack), m.factor, false, m.packPrice,
                                    barcode.isEmpty() ? QString() : QLatin1Char('1') + barcode};
        const auto saved = catalog.saveItem(draft, owner);
        if (!saved.ok())
            qFatal("%s: %s", m.key, qPrintable(errorText(saved.error())));
        ids.insert(key, saved.value());

        const Milli first = m.stock > 0 ? m.stock : 10000;
        const auto unit = catalog.item(saved.value())->base().id;
        bool good = stock.receive(saved.value(), unit, first, mulDivRound(m.cost, first, 1000), owner).ok();
        if (m.stock == 0)
            good = good && stock.correctTo(saved.value(), 0, CorrectionReason::Miscount, {}, {}, owner).ok();
        if (!good)
            qFatal("Stok awal %s gagal", m.key);
    }
    return ids;
}

qint64 Shop::unit(const char *key, const QString &name) const
{
    const auto item = catalog->item(id(key));
    for (const auto &u : item->units) {
        if (name.isEmpty() ? u.isBase : u.name == name)
            return u.id;
    }
    qFatal("%s tidak punya satuan %s", key, qPrintable(name));
    return 0;
}

StockState Shop::state(const char *key) const
{
    Query q(*db, QStringLiteral("SELECT stock_qty, stock_value, last_unit_cost, has_cost FROM items WHERE id = ?"), {id(key)});
    if (!q.next())
        qFatal("%s tidak ada", key);
    return {q.i64(0), q.i64(1), q.i64(2), q.flag(3)};
}

QHash<QString, StockState> Shop::allStates() const
{
    QHash<QString, StockState> states;
    for (auto it = ids.begin(); it != ids.end(); ++it) {
        auto s = state(qPrintable(it.key()));
        s.lastUnitCost = 0; // boleh berubah; yang harus kembali tepat adalah stok dan nilainya
        states.insert(it.key(), s);
    }
    return states;
}

QString Shop::verifyAll() const
{
    // Tiap pertanyaan menghitung baris yang salah.
    const QList<std::pair<QString, QString>> checks{
        {QStringLiteral("stok berbeda dari jumlah riwayatnya"),
         QStringLiteral("SELECT count(*) FROM items i WHERE i.stock_qty <> (SELECT coalesce(sum(qty), 0) FROM stock_moves m"
                        " WHERE m.item_id = i.id)")},
        {QStringLiteral("nilai stok berbeda dari jumlah riwayatnya"),
         QStringLiteral("SELECT count(*) FROM items i WHERE i.stock_value <> (SELECT coalesce(sum(value), 0) FROM"
                        " stock_moves m WHERE m.item_id = i.id)")},
        {QStringLiteral("saldo riwayat minus"),
         QStringLiteral("SELECT count(*) FROM stock_moves WHERE balance_qty < 0 OR balance_value < 0")},
        {QStringLiteral("stok nol masih bernilai"),
         QStringLiteral("SELECT count(*) FROM items WHERE stock_qty = 0 AND stock_value <> 0")},
        {QStringLiteral("saldo terakhir berbeda dari stok"),
         QStringLiteral("SELECT count(*) FROM items i JOIN stock_moves m ON m.id = (SELECT max(id) FROM stock_moves"
                        " WHERE item_id = i.id) WHERE m.balance_qty <> i.stock_qty OR m.balance_value <> i.stock_value")},
        {QStringLiteral("subtotal berbeda dari jumlah barisnya"),
         QStringLiteral("SELECT count(*) FROM sales s WHERE s.subtotal <> (SELECT coalesce(sum(amount), 0) FROM sale_lines"
                        " WHERE sale_id = s.id)")},
        {QStringLiteral("diskon berbeda dari jumlah bagiannya"),
         QStringLiteral("SELECT count(*) FROM sales s WHERE s.discount <> (SELECT coalesce(sum(discount_share), 0) FROM"
                        " sale_lines WHERE sale_id = s.id)")},
        {QStringLiteral("pembayaran berbeda dari total"),
         QStringLiteral("SELECT count(*) FROM sales s WHERE s.total <> (SELECT coalesce(sum(amount), 0) FROM payments"
                        " WHERE sale_id = s.id)")},
        {QStringLiteral("kembalian salah"),
         QStringLiteral("SELECT count(*) FROM payments WHERE tendered - change <> amount")},
        {QStringLiteral("modal baris berbeda dari riwayat stok"),
         QStringLiteral("SELECT count(*) FROM sales s WHERE (SELECT sum(cost) FROM sale_lines WHERE sale_id = s.id)"
                        " <> (SELECT -sum(value) FROM stock_moves WHERE sale_id = s.id AND kind = 1)")},
        {QStringLiteral("transaksi batal tidak mengembalikan stok dan nilainya tepat"),
         QStringLiteral("SELECT count(*) FROM voids v WHERE (SELECT count(*) FROM (SELECT item_id FROM stock_moves WHERE"
                        " sale_id = v.sale_id GROUP BY item_id HAVING sum(qty) <> 0 OR sum(value) <> 0)) > 0")},
        {QStringLiteral("stok kembali tanpa pembatalan"),
         QStringLiteral("SELECT count(*) FROM stock_moves WHERE kind = 2 AND sale_id NOT IN (SELECT sale_id FROM voids)")},
        {QStringLiteral("pembayaran tunai berbeda dari yang masuk laci"),
         QStringLiteral("SELECT count(*) FROM sales s WHERE s.id >= %1 AND"
                        " (SELECT coalesce(sum(amount), 0) FROM payments WHERE sale_id = s.id AND method = 0)"
                        " <> (SELECT coalesce(sum(amount), 0) FROM cash_moves WHERE sale_id = s.id AND kind = 0)")
             .arg(firstSaleWithCash)},
        {QStringLiteral("uang yang keluar karena pembatalan salah"),
         QStringLiteral("SELECT count(*) FROM voids v JOIN sales s ON s.id = v.sale_id WHERE v.at >= %1 AND"
                        " -(SELECT coalesce(sum(amount), 0) FROM cash_moves WHERE sale_id = v.sale_id AND kind = 4) <>"
                        " CASE WHEN EXISTS (SELECT 1 FROM payments WHERE sale_id = v.sale_id AND method = 3)"
                        " THEN (SELECT coalesce(sum(amount), 0) FROM payments WHERE sale_id = v.sale_id AND method = 0)"
                        " + (SELECT coalesce(sum(amount), 0) FROM debt_entries WHERE sale_id = v.sale_id AND kind = 4 AND return_id IS NULL)"
                        " WHEN v.refund_method = 0 THEN s.total ELSE 0 END")
             .arg(upgradedAt)},
        {QStringLiteral("uang laci tanpa sebabnya"),
         QStringLiteral("SELECT count(*) FROM cash_moves m WHERE (m.kind IN (0, 4, 5) AND m.sale_id IS NULL)"
                        " OR (m.kind = 4 AND m.sale_id NOT IN (SELECT sale_id FROM voids)) OR (m.kind = 5) <> (m.return_id IS NOT NULL)"
                        " OR (m.kind IN (0, 1, 2)) <> (m.amount > 0)")},
        {QStringLiteral("dua baris laci untuk satu kejadian"),
         QStringLiteral("SELECT count(*) FROM (SELECT 1 FROM cash_moves WHERE kind IN (0, 4) GROUP BY sale_id, kind HAVING count(*) > 1)")},
        {QStringLiteral("hasil Tutup kasir berbeda dari isinya"),
         QStringLiteral("SELECT count(*) FROM shifts s WHERE s.is_open IS NULL AND s.expected <> s.opening"
                        " + (SELECT coalesce(sum(amount), 0) FROM cash_moves WHERE shift_id = s.id)")},
        {QStringLiteral("sisa kasbon pernah minus"),
         QStringLiteral("SELECT count(*) FROM (SELECT sum(amount) OVER (PARTITION BY customer_id ORDER BY id) AS balance FROM debt_entries)"
                        " WHERE balance < 0")},
        {QStringLiteral("kasbon belanja berbeda dari bukunya"),
         QStringLiteral("SELECT count(*) FROM sales s WHERE"
                        " (SELECT coalesce(sum(amount), 0) FROM payments WHERE sale_id = s.id AND method = 3)"
                        " <> (SELECT coalesce(sum(amount), 0) FROM debt_entries WHERE sale_id = s.id AND kind = 0)")},
        {QStringLiteral("kasbon transaksi batal belum dikembalikan"),
         QStringLiteral("SELECT count(*) FROM voids v WHERE (SELECT coalesce(sum(amount), 0) FROM debt_entries WHERE sale_id = v.sale_id"
                        " AND kind IN (0, 2)) <> 0")},
        {QStringLiteral("retur melebihi yang dijual, atau yang kembali seluruhnya tidak tepat"),
         QStringLiteral("SELECT count(*) FROM (SELECT l.base_qty AS q, l.amount - l.discount_share AS a, l.cost AS c, sum(r.base_qty) AS rq,"
                        " sum(r.amount) AS ra, sum(r.cost) AS rc FROM return_lines r JOIN sale_lines l ON l.id = r.sale_line_id GROUP BY l.id)"
                        " WHERE rq > q OR ra > a OR rc > c OR (rq = q AND (ra <> a OR rc <> c))")},
        {QStringLiteral("uang retur berbeda dari barisnya, lacinya, atau kasbonnya"),
         QStringLiteral("SELECT count(*) FROM returns t WHERE t.total <> (SELECT sum(amount) FROM return_lines WHERE return_id = t.id)"
                        " OR t.to_cash <> -(SELECT coalesce(sum(amount), 0) FROM cash_moves WHERE return_id = t.id AND kind = 5)"
                        " OR t.to_debt <> -(SELECT coalesce(sum(amount), 0) FROM debt_entries WHERE return_id = t.id AND kind IN (3, 4))")},
        {QStringLiteral("stok retur berbeda dari barisnya"),
         QStringLiteral("SELECT count(*) FROM (SELECT DISTINCT sale_id AS id FROM returns) s WHERE"
                        " (SELECT sum(r.base_qty) || '/' || sum(r.cost) FROM return_lines r JOIN returns t ON t.id = r.return_id WHERE t.sale_id = s.id)"
                        " <> (SELECT sum(qty) || '/' || sum(value) FROM stock_moves WHERE sale_id = s.id AND kind = 3)")},
        {QStringLiteral("transaksi batal punya retur"),
         QStringLiteral("SELECT count(*) FROM returns WHERE sale_id IN (SELECT sale_id FROM voids)")},
        {QStringLiteral("cicilan tunai berbeda dari yang masuk laci"),
         QStringLiteral("SELECT count(*) FROM customers c WHERE"
                        " -(SELECT coalesce(sum(amount), 0) FROM debt_entries WHERE customer_id = c.id AND kind = 1 AND method = 0)"
                        " <> (SELECT coalesce(sum(amount), 0) FROM cash_moves WHERE customer_id = c.id AND kind = 1)")},
    };
    QStringList wrong;
    // Pembagian kasbon ke tiap belanja harus selalu habis, dan tidak ada bagian yang minus.
    for (const auto &customer : customers->list()) {
        Rupiah open = 0;
        bool good = true;
        for (const auto &item : debtItems(*db, customer.id)) {
            open += item.open;
            good = good && item.open >= 0 && item.paid >= 0 && item.forgiven >= 0;
        }
        if (!good || open != customer.debt)
            wrong << QStringLiteral("pembagian kasbon pelanggan %1 salah").arg(customer.id);

        // Uang yang diterima dari pelanggan ini dikurangi yang dikembalikan. Tidak pernah kurang dari nol, dan harus
        // sama dengan barang yang masih dibawanya dikurangi yang belum dibayar dan yang diikhlaskan.
        const auto one = [&](const char *sql) { return number(QString::fromLatin1(sql).arg(customer.id)); };
        const Rupiah money = one("SELECT coalesce(sum(p.amount), 0) FROM payments p JOIN debt_entries d ON d.sale_id = p.sale_id AND d.kind = 0"
                                 " WHERE p.method = 0 AND d.customer_id = %1")
            - one("SELECT coalesce(sum(amount), 0) FROM debt_entries WHERE kind = 1 AND customer_id = %1")
            + one("SELECT coalesce(sum(m.amount), 0) FROM cash_moves m JOIN debt_entries d ON d.sale_id = m.sale_id AND d.kind = 0"
                  " WHERE m.kind IN (4, 5) AND d.customer_id = %1");
        const Rupiah goods = one("SELECT coalesce(sum(s.total), 0) FROM sales s JOIN debt_entries d ON d.sale_id = s.id AND d.kind = 0"
                                 " WHERE s.id NOT IN (SELECT sale_id FROM voids) AND d.customer_id = %1")
            - one("SELECT coalesce(sum(r.total), 0) FROM returns r JOIN debt_entries d ON d.sale_id = r.sale_id AND d.kind = 0"
                  " WHERE d.customer_id = %1");
        const Rupiah corrected = one("SELECT coalesce(sum(amount), 0) FROM debt_entries WHERE kind = 5 AND customer_id = %1");
        if (money < 0 || money != goods + corrected - customer.debt)
            wrong << QStringLiteral("uang dari pelanggan %1 tidak cocok dengan barangnya").arg(customer.id);
    }
    // Laporan untuk seluruh isi toko: omzet, cara bayar, titik per hari, barang, dan daftar transaksi harus satu jumlah.
    Query span(*db, QStringLiteral("SELECT min(day), max(day) FROM (SELECT day FROM sales UNION ALL SELECT day FROM returns)"));
    if (span.next() && !span.isNull(0)) {
        const DateRange all{QDate::fromString(span.text(0), Qt::ISODate), QDate::fromString(span.text(1), Qt::ISODate)};
        const auto summary = reports->summary(all);
        const auto methods = reports->methods(all);
        Rupiah byMethod = 0, byDay = 0, byItem = 0, byRow = 0, profitByDay = 0, profitByItem = 0;
        int sold = 0;
        for (const auto amount : methods)
            byMethod += amount;
        for (const auto &point : reports->points(all)) {
            byDay += point.revenue;
            profitByDay += point.profit;
            sold += point.sales;
        }
        for (const auto &item : reports->items(all)) {
            byItem += item.revenue;
            profitByItem += item.profit;
        }
        for (const auto &row : reports->ledger(all))
            byRow += row.revenue;
        if (byMethod != summary.revenue || byDay != summary.revenue || byItem != summary.revenue || byRow != summary.revenue
            || sold != summary.sales)
            wrong << QStringLiteral("omzet laporan tidak satu jumlah: %1, cara bayar %2, hari %3, barang %4, daftar %5")
                         .arg(summary.revenue).arg(byMethod).arg(byDay).arg(byItem).arg(byRow);
        if (profitByDay != summary.profit || profitByItem != summary.profit)
            wrong << QStringLiteral("laba laporan tidak satu jumlah: %1, hari %2, barang %3").arg(summary.profit).arg(profitByDay).arg(profitByItem);

        // Tunai di laporan dan tunai di laci. Penjualan versi 0.1 tidak punya baris laci, jadi keduanya dihitung tanpa itu.
        const auto sum = [&](const char *sql, qint64 from) { return number(QString::fromLatin1(sql).arg(from)); };
        const auto reported = [&](qint64 from) {
            return sum("SELECT coalesce(sum(amount), 0) FROM payments WHERE method = 0 AND sale_id >= %1 AND sale_id NOT IN (SELECT sale_id FROM voids)", from)
                - sum("SELECT coalesce(sum(to_cash), 0) FROM returns WHERE sale_id >= %1", from);
        };
        const Rupiah drawer = sum("SELECT coalesce(sum(amount), 0) FROM cash_moves WHERE kind IN (0, 4, 5) AND sale_id >= %1", firstSaleWithCash)
            + sum("SELECT coalesce(sum(s.total), 0) FROM voids v JOIN sales s ON s.id = v.sale_id JOIN payments p ON p.sale_id = s.id"
                  " WHERE v.refund_method = 0 AND p.method IN (1, 2) AND s.id >= %1", firstSaleWithCash)
            + sum("SELECT coalesce(sum(amount), 0) FROM debt_entries WHERE kind = 4 AND return_id IS NULL AND sale_id >= %1", firstSaleWithCash);
        if (reported(0) != methods[0] || reported(firstSaleWithCash) != drawer)
            wrong << QStringLiteral("tunai di laporan %1, di laci %2").arg(reported(firstSaleWithCash)).arg(drawer);
    }
    for (const auto &[what, sql] : checks) {
        if (const auto count = number(sql); count != 0)
            wrong << QStringLiteral("%1 (%2)").arg(what).arg(count);
    }
    return wrong.join(QStringLiteral("; "));
}

Cart cartOf(const CatalogService &catalog, const QHash<QString, qint64> &ids, std::initializer_list<std::pair<const char *, Milli>> lines)
{
    Cart c = Cart::fresh();
    for (const auto &[text, qty] : lines) {
        const auto parts = QString::fromLatin1(text).split(QLatin1Char('/'));
        const auto item = catalog.item(ids.value(parts[0]));
        if (!item)
            qFatal("Barang contoh %s tidak ada", text);
        for (const auto &unit : item->units) {
            if (parts.size() == 1 ? unit.isBase : unit.name == parts[1])
                c.lines << CartLine{item->id, unit.id, qty};
        }
    }
    return c;
}

Cart Shop::cart(std::initializer_list<std::pair<const char *, Milli>> lines) const
{
    return cartOf(*catalog, ids, lines);
}

SampleDay playSampleDay(const DayServices &on, SampleDay::Part part)
{
    const auto must = [](const auto &result, const char *what) {
        if (!result.ok())
            qFatal("Hari contoh, %s: %s %s", what, qPrintable(errorText(result.error())), qPrintable(result.error().detail));
        if constexpr (requires { result.value(); })
            return result.value();
    };
    const auto when = [&](int hour, int minute) { on.clock.t = QDateTime({2026, 12, 23}, {hour, minute}); };
    const auto sell = [&](std::initializer_list<std::pair<const char *, Milli>> lines, PaymentInput payment, Rupiah discount = 0) {
        auto cart = cartOf(on.catalog, on.ids, lines);
        cart.discount = discount;
        const auto total = on.sales.price(cart).total;
        if (payment.method == PayMethod::Cash && payment.tendered == 0)
            payment.tendered = total;
        return must(on.sales.finalize(cart, payment, {total}, on.cashier), "penjualan").saleId;
    };
    const Actor allowed{on.cashier.userId, on.owner.userId};
    SampleDay day;
    when(7, 2);
    if (!on.shifts.current())
        must(on.shifts.open(200'000, on.cashier), "modal awal");
    when(8, 5);
    sell({{"mi", 5000}, {"telur", 500}, {"beras", 2000}, {"minyak", 1000}, {"gula", 1000}, {"kopi", 1000}, {"teh", 2000}},
         {PayMethod::Cash, 150'000}, 2000);
    when(9, 10);
    day.qris = sell({{"gas", 1000}, {"galon", 2000}}, {PayMethod::Qris});
    when(10, 20);
    const auto wrong = sell({{"deterjen", 1000}, {"sabun", 3000}}, {PayMethod::Cash, 50'000});
    when(10, 26);
    must(on.sales.voidSale(wrong, VoidReason::WrongItem, {}, PayMethod::Cash, allowed), "pembatalan");
    when(11, 0);
    sell({{"beras", 10'000}, {"minyak", 2000}}, {PayMethod::Transfer});
    when(13, 0);
    for (const auto &unit : on.catalog.item(on.ids.value(QStringLiteral("mi")))->units) {
        if (!unit.isBase)
            must(on.stock.receive(on.ids.value(QStringLiteral("mi")), unit.id, 2000, 236'000, on.owner), "barang masuk");
    }
    when(14, 30);
    day.dus = sell({{"mi/dus", 1000}}, {PayMethod::Cash, 130'000});
    when(15, 10);
    const auto known = on.customers.list(QStringLiteral("Bu Ani"));
    day.ani = known.isEmpty() ? must(on.customers.save({0, QStringLiteral("Bu Ani")}, on.cashier), "pelanggan") : known.first().id;
    day.credit = sell({{"beras", 5000}, {"minyak", 1000}}, {PayMethod::Debt, 37'000, day.ani});
    when(16, 0);
    must(on.customers.payInstallment(day.ani, 25'000, PayMethod::Cash, on.cashier), "cicilan");
    when(16, 30);
    must(on.shifts.addCash(CashKind::Out, 20'000, QStringLiteral("Beli es batu"), on.cashier), "uang keluar");
    when(17, 0);
    if (part == SampleDay::Full) {
        const auto line = on.returns.lines(day.dus).first().saleLineId;
        must(on.returns.save({day.dus, {{line, 5000}}, ReturnReason::WrongItem}, allowed), "retur");
    }
    return day;
}

SampleDay Shop::sampleDay(SampleDay::Part part)
{
    if (ids.isEmpty())
        seedMockItems();
    return playSampleDay({clock, *catalog, *stock, *sales, *shifts, *customers, *returns, ids, owner(), cashier()}, part);
}

void Shop::returnFrom(qint64 saleId, const char *key, Milli baseQty)
{
    const auto name = catalog->item(id(key))->name;
    for (const auto &line : returns->lines(saleId)) {
        if (line.itemName != name)
            continue;
        const auto saved = returns->save({saleId, {{line.saleLineId, baseQty}}, ReturnReason::WrongItem}, approvedByOwner());
        if (!saved.ok())
            qFatal("Retur contoh gagal: %s", qPrintable(errorText(saved.error())));
        return;
    }
    qFatal("Transaksi itu tidak berisi %s", key);
}

void Shop::adopt(const OldShop &old)
{
    closeDb();
    for (const auto &suffix : {"", "-wal", "-shm"})
        QFile::remove(path() + QLatin1StringView(suffix));
    if (!QFile::copy(old.path, path()))
        qFatal("Toko 0.1 tidak bisa disalin");
    reopenDb();
    ownerId = number(QStringLiteral("SELECT id FROM users WHERE role = 1"));
    cashierId = number(QStringLiteral("SELECT id FROM users WHERE role = 0"));
    for (const auto &m : kMockItems) {
        Query q(*db, QStringLiteral("SELECT id FROM items WHERE name = ?"), {QString::fromLatin1(m.name)});
        if (q.next())
            ids.insert(QString::fromLatin1(m.key), q.i64(0));
    }
    firstSaleWithCash = number(QStringLiteral("SELECT max(id) + 1 FROM sales"));
    upgradedAt = toStored(QDateTime(QDate(2026, 12, 23), QTime(23, 0)));
}

Cart Shop::mockCart() const
{
    Cart c = cart({{"mi", 5000}, {"telur", 500}, {"beras", 2000}, {"minyak", 1000}, {"gula", 1000}, {"kopi", 1000}, {"teh", 2000}});
    c.discount = 2000;
    return c;
}

SaleResult Shop::sell(const Cart &cart, PayMethod method, Rupiah tendered)
{
    const Rupiah total = sales->price(cart).total;
    auto r = sales->finalize(cart, {method, tendered == 0 ? total : tendered}, {total}, cashier());
    if (!r.ok())
        qFatal("Penjualan contoh gagal: %s %s", qPrintable(errorText(r.error())), qPrintable(r.error().detail));
    return r.value();
}

CreditShop::CreditShop()
{
    seedMockItems();
    shiftId = shifts->open(0, cashier()).value();
    ani = customers->save({0, QStringLiteral("Bu Ani")}, cashier()).value();
}

Cart CreditShop::worth(Rupiah total) const
{
    return cart({{"beras", total / 15}}); // 15.000 per kg
}

SaleResult CreditShop::sellOnCredit(const Cart &cart, qint64 customerId, Rupiah down)
{
    const auto r = sales->finalize(cart, {PayMethod::Debt, down, customerId}, {sales->price(cart).total}, cashier());
    if (!r.ok())
        qFatal("Kasbon contoh gagal: %s %s", qPrintable(errorText(r.error())), qPrintable(r.error().detail));
    return r.value();
}

Refund CreditShop::voidAll(const SaleResult &sale)
{
    const auto preview = sales->voidPreview(sale.saleId, PayMethod::Cash);
    const Rupiah cashBefore = number(QStringLiteral("SELECT coalesce(sum(amount), 0) FROM cash_moves"));
    const Rupiah debtBefore = debtOf(*db, ani);
    const auto done = sales->voidSale(sale.saleId, VoidReason::WrongItem, {}, PayMethod::Cash, owner());
    if (!preview.ok() || !done.ok())
        qFatal("Pembatalan contoh gagal: %s", done.ok() ? "" : qPrintable(errorText(done.error()) + done.error().detail));
    // Yang tersimpan harus sama dengan yang ditunjukkan ke Pemilik.
    if (cashBefore - number(QStringLiteral("SELECT coalesce(sum(amount), 0) FROM cash_moves")) != preview.value().cash
        || debtBefore - debtOf(*db, ani) != preview.value().debt || preview.value().total() != sale.total)
        qFatal("Pratinjau pembatalan berbeda dari yang disimpan");
    return preview.value();
}

void fillBigShop(Database &db, qint64 cashierId)
{
    using namespace Qt::StringLiterals;
    const auto run = [](const Query &q) {
        if (!q.ok())
            qFatal("Toko besar: %s", qPrintable(q.error()));
    };
    Transaction t(db);
    run(Query(db,
                  u"WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 10000)"
                  " INSERT INTO items(id, name, name_key, category_id, kind, stock_qty, stock_value, has_cost, low_qty, created_at)"
                  " SELECT i, 'Barang ' || (i * 7919 % 10007) || ' rasa ' || (i % 97), 'barang ' || (i * 7919 % 10007) || ' rasa ' || (i % 97),"
                  " 1 + i % 5, 0, 1000000000, 1000000000, 1, 5000, 0 FROM n"_s));
    run(Query(db, u"INSERT INTO item_units(item_id, name, factor, is_base, price, barcode)"
                      " SELECT id, 'pcs', 1000, 1, 1000 + id, CASE WHEN id % 10 > 0 THEN '899' || (1000000000 + id) END FROM items"_s));
    run(Query(db,
                  u"WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 100000)"
                  " INSERT INTO sales(id, token, day, number, created_at, user_id, subtotal, discount, total)"
                  " SELECT i, 't' || i, date('2025-12-23', '+' || (i * 365 / 100000) || ' days'), i, i, ?, 3000, 0, 3000 FROM n"_s,
                  {cashierId}));
    run(Query(db, u"INSERT INTO sale_lines(sale_id, position, item_id, item_name, kind, unit_name, unit_factor, qty,"
                      " base_qty, unit_price, amount, discount_share, cost)"
                      " SELECT s.id, k.p, (s.id * 7 + k.p * 13) % 10000 + 1, 'Barang', 0, 'pcs', 1000, 1000, 1000, 1000, 1000, 0, 800"
                      " FROM sales s JOIN (SELECT 0 AS p UNION ALL SELECT 1 UNION ALL SELECT 2) k"_s));
    // Tiap transaksi ke-20 dikasbon oleh salah satu dari 300 pelanggan.
    run(Query(db, u"INSERT INTO payments(sale_id, method, amount, tendered, change)"
                      " SELECT id, CASE WHEN id % 20 = 7 THEN 3 ELSE id % 3 END, 3000, 3000, 0 FROM sales"_s));
    run(Query(db,
                  u"INSERT INTO stock_moves(item_id, at, day, kind, qty, value, balance_qty, balance_value, sale_id, user_id)"
                  " SELECT l.item_id, s.created_at, s.day, 1, -1000, -800, 1000000000, 1000000000, s.id, ? FROM sale_lines l"
                  " JOIN sales s ON s.id = l.sale_id"_s,
                  {cashierId}));
    run(Query(db, u"WITH RECURSIVE n(i) AS (SELECT 1 UNION ALL SELECT i + 1 FROM n WHERE i < 300)"
                      " INSERT INTO customers(id, name, name_key, phone, created_at) SELECT i, 'Pelanggan ' || i, 'pelanggan ' || i, '08' || i, 0 FROM n"_s));
    run(Query(db, u"INSERT INTO debt_entries(customer_id, at, day, kind, amount, sale_id, method, user_id) SELECT c, at, day, kind, amount, sale, method, ? FROM"
                      " (SELECT 1 + id % 300 AS c, created_at AS at, day, 0 AS kind, 3000 AS amount, id AS sale, NULL AS method FROM sales WHERE id % 20 = 7"
                      " UNION ALL SELECT 1 + id % 300, created_at + 1, day, 1, -3000, NULL, 0 FROM sales WHERE id % 20 = 7 AND id % 200 <> 7) ORDER BY at"_s,
              {cashierId}));
    run(Query(db, u"INSERT INTO shifts(id, is_open, opened_at, opened_day, opened_by, opening, closed_at, closed_by, expected, counted, counts)"
                      " SELECT row_number() OVER (ORDER BY day), NULL, min(id), day, ?, 100000, max(id), ?, 0, 0, 1 FROM sales GROUP BY day"_s,
              {cashierId, cashierId}));
    run(Query(db, u"INSERT INTO cash_moves(shift_id, at, day, kind, amount, sale_id, user_id) SELECT h.id, s.created_at, s.day, 0, 3000, s.id, ?"
                      " FROM sales s JOIN payments p ON p.sale_id = s.id AND p.method = 0 JOIN shifts h ON h.opened_day = s.day"_s,
              {cashierId}));
    run(Query(db, u"INSERT INTO cash_moves(shift_id, at, day, kind, amount, customer_id, user_id) SELECT h.id, d.at, d.day, 1, 3000, d.customer_id, ?"
                      " FROM debt_entries d JOIN shifts h ON h.opened_day = d.day WHERE d.kind = 1"_s,
              {cashierId}));
    // Tiap transaksi ke-50 mengembalikan satu barang.
    run(Query(db, u"INSERT INTO returns(id, sale_id, at, day, user_id, approved_by, reason, note, total, to_debt, to_cash, to_transfer)"
                      " SELECT id, id, created_at + 5, day, ?, ?, 1, '', 1000, 0, 1000, 0 FROM sales WHERE id % 50 = 3"_s,
              {cashierId, cashierId}));
    run(Query(db, u"INSERT INTO return_lines(return_id, sale_line_id, base_qty, amount, cost)"
                      " SELECT t.id, l.id, 1000, 1000, 800 FROM returns t JOIN sale_lines l ON l.sale_id = t.sale_id AND l.position = 0"_s));
    run(Query(db, u"INSERT INTO cash_moves(shift_id, at, day, kind, amount, sale_id, return_id, user_id) SELECT h.id, t.at, t.day, 5, -1000, t.sale_id, t.id, ?"
                      " FROM returns t JOIN shifts h ON h.opened_day = t.day"_s,
              {cashierId}));
    if (!t.commit())
        qFatal("Toko besar gagal dibuat");
}
