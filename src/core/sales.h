#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"
#include "core/paymethod.h"
#include "core/quantity.h"
#include "core/settings.h"

namespace ks {

class AuthService;

struct CartLine
{
    qint64 itemId = 0;
    qint64 unitId = 0;
    Milli qty = 0;

    bool operator==(const CartLine &) const = default;
};

struct Cart
{
    QString token; // cuma bisa dibayar sekali
    QList<CartLine> lines;
    Rupiah discount = 0;
    std::optional<qint64> discountApprovedBy;
    Rupiah discountApprovedFor = 0; // izinnya hangus kalau belanjanya jadi lebih kecil
    QString label;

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
    Milli factor = 1000;
    Milli baseQty = 0;
    Milli stockQty = 0;
    Rupiah unitPrice = 0;
    Rupiah amount = 0;
    bool available = false;
    bool enoughStock = false;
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
    Rupiah tendered = 0;                      // kasbon: uang mukanya
    std::optional<qint64> customerId = {};
};

struct SaleOptions
{
    Rupiah expectedTotal = 0;
    bool clockApproved = false; // jam komputer mundur, sudah diizinkan Pemilik
};

struct SaleResult
{
    qint64 saleId = 0;
    int number = 0;
    QString day;
    Rupiah total = 0;
    Rupiah change = 0;
    Rupiah debt = 0;
};

struct Refund
{
    Rupiah debt = 0;
    Rupiah forgiven = 0; // yang dulu diikhlaskan
    Rupiah cash = 0;
    Rupiah transfer = 0;

    Rupiah total() const { return debt + forgiven + cash + transfer; }
    bool operator==(const Refund &) const = default;
};

// uang yang sudah diserahkan ke pembeli
struct MoneyBack
{
    Rupiah cash = 0;
    Rupiah transfer = 0;

    bool operator==(const MoneyBack &) const = default;
};

enum class VoidReason { WrongItem = 0, CustomerCancelled = 1, WrongMethod = 2, Other = 3 };

enum class ReturnReason { Damaged = 0, WrongItem = 1, ChangedMind = 2, Other = 3 };

struct SaleRow
{
    qint64 id = 0;
    int number = 0;
    QDateTime at;
    QString items;
    PayMethod method = PayMethod::Cash;
    Rupiah total = 0;
    bool voided = false;
    QString customer;
    Rupiah returned = 0;
};

struct ReceiptLine
{
    QString name;
    QString unit;
    Milli qty = 0;
    Rupiah unitPrice = 0;
    Rupiah amount = 0;
};

struct ReceiptReturn
{
    QDateTime at;
    QString by;
    QString allowedBy;
    ReturnReason reason = ReturnReason::WrongItem;
    QString note;
    Rupiah total = 0;
    QList<ReceiptLine> lines;
    MoneyBack given;
};

struct Receipt
{
    ShopInfo shop;
    QByteArray logo;
    qint64 saleId = 0;
    int number = 0;
    QDateTime at;
    QString cashier;
    QList<ReceiptLine> lines;
    Rupiah subtotal = 0;
    Rupiah discount = 0;
    Rupiah total = 0;
    PayMethod method = PayMethod::Cash;
    Rupiah tendered = 0;
    Rupiah change = 0;
    Rupiah debt = 0;
    QString customer;
    bool copy = false;
    std::optional<QDateTime> voidedAt;
    std::optional<VoidReason> voidReason;
    QString voidNote;
    QString voidedBy;
    QString voidAllowedBy;
    MoneyBack voidBack;
    QList<ReceiptReturn> returns;
};

QString receiptNumber(int number);
// nomornya mulai lagi tiap hari, jadi struk dari hari lain diberi tanggal
QString receiptNumber(int number, const QDate &soldOn, const QDate &seenOn);
// jam komputer lebih lambat dari penjualan terakhir
bool clockIsBehind(const Database &db, const Clock &clock);

class SaleService
{
public:
    SaleService(Database &db, const Clock &clock, const AuthService &auth, const Settings &settings)
        : m_db(db), m_clock(clock), m_auth(auth), m_settings(settings)
    {
    }

    PricedCart price(const Cart &cart) const;
    static Result<void> check(const PricedCart &priced);
    Result<void> checkQty(const Cart &cart, qint64 itemId) const;

    // token yang sama = transaksi yang sama
    Result<SaleResult> finalize(const Cart &cart, const PaymentInput &payment, const SaleOptions &options, const Actor &actor);

    Result<Refund> voidSale(qint64 saleId, VoidReason reason, const QString &note, PayMethod refund, const Actor &actor);

    Result<Refund> voidPreview(qint64 saleId, PayMethod refund) const;

    QList<SaleRow> list(const QString &day, const QString &text = {}) const;
    QDate lastDay() const;
    std::optional<Receipt> receipt(qint64 saleId) const;

private:
    std::optional<SaleResult> findByToken(const QString &token) const;
    struct VoidPlan;
    Result<VoidPlan> planVoid(qint64 saleId, PayMethod refund) const;

    Database &m_db;
    const Clock &m_clock;
    const AuthService &m_auth;
    const Settings &m_settings;
};

} // namespace ks
