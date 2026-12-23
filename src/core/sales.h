#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"
#include "core/quantity.h"

namespace ks {

class AuthService;
class Settings;

enum class PayMethod { Cash = 0, Qris = 1, Transfer = 2, Debt = 3 }; // Kasbon baru ada di versi 0.2

struct CartLine
{
    qint64 itemId = 0;
    qint64 unitId = 0;
    Milli qty = 0; // dalam satuan yang dipilih

    bool operator==(const CartLine &) const = default;
};

struct Cart
{
    QString token; // penanda unik, hanya bisa dibayar sekali
    QList<CartLine> lines;
    Rupiah discount = 0;
    std::optional<qint64> discountApprovedBy;
    QString label; // nama untuk keranjang yang ditahan

    static Cart fresh();
    bool operator==(const Cart &) const = default;
};

struct PricedLine
{
    CartLine line;
    QString itemName;
    QString unitName;
    QString baseUnitName;
    SellKind kind = SellKind::Count;
    bool isBase = true;
    Milli factor = 1000; // seperseribu satuan dasar per satuan jual
    Milli baseQty = 0;
    Milli stockQty = 0;
    Rupiah unitPrice = 0;
    Rupiah amount = 0;
    bool available = false;   // salah kalau barang diarsipkan atau satuannya dihapus
    bool enoughStock = false; // menjumlahkan semua satuan barang yang sama
};

struct PricedCart
{
    QList<PricedLine> lines;
    Rupiah subtotal = 0;
    Rupiah discount = 0;
    Rupiah total = 0;
};

struct PaymentInput
{
    PayMethod method = PayMethod::Cash;
    Rupiah tendered = 0; // hanya untuk tunai
};

struct SaleOptions
{
    Rupiah expectedTotal = 0;   // total yang dilihat kasir; berbeda berarti harga baru saja berubah
    bool clockApproved = false; // Pemilik mengizinkan walau jam komputer mundur
};

struct SaleResult
{
    qint64 saleId = 0;
    int number = 0;
    QString day;
    Rupiah total = 0;
    Rupiah change = 0;
};

class SaleService
{
public:
    SaleService(Database &db, const Clock &clock, const AuthService &auth, const Settings &settings)
        : m_db(db), m_clock(clock), m_auth(auth), m_settings(settings)
    {
    }

    PricedCart price(const Cart &cart) const;
    Result<void> checkQty(const Cart &cart, qint64 itemId) const;

    // Berhasil semua atau batal semua. Token yang sudah pernah dibayar mengembalikan transaksi yang sama.
    Result<SaleResult> finalize(const Cart &cart, const PaymentInput &payment, const SaleOptions &options, const Actor &actor);

private:
    Result<void> checkClock(const SaleOptions &options, const Actor &actor) const;
    std::optional<SaleResult> findByToken(const QString &token) const;

    Database &m_db;
    const Clock &m_clock;
    const AuthService &m_auth;
    const Settings &m_settings;
};

} // namespace ks
