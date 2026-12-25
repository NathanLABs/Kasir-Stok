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
    Milli qty = 0; // dalam satuan yang dipilih

    bool operator==(const CartLine &) const = default;
};

struct Cart
{
    QString token; // penanda unik, hanya bisa dibayar sekali
    QList<CartLine> lines;
    Rupiah discount = 0;
    std::optional<qint64> discountApprovedBy;
    Rupiah discountApprovedFor = 0; // belanja waktu diizinkan; izinnya gugur kalau belanjanya menjadi lebih kecil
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
    Rupiah tendered = 0;                      // tunai: uang yang diterima; kasbon: uang tunai yang dibayar dulu
    std::optional<qint64> customerId = {};    // wajib untuk kasbon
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
    Rupiah debt = 0; // yang masuk kasbon
};

// Uang untuk barang yang kembali, karena pembatalan atau retur.
struct Refund
{
    Rupiah debt = 0;     // sisa kasbon pelanggannya berkurang sebanyak ini
    Rupiah forgiven = 0; // kasbon yang dulu diikhlaskan, jadi tidak dikembalikan
    Rupiah cash = 0;     // keluar dari laci
    Rupiah transfer = 0;

    Rupiah total() const { return debt + forgiven + cash + transfer; }
    bool operator==(const Refund &) const = default;
};

// Salah barang, Pembeli tidak jadi, Salah cara bayar, Alasan lain
enum class VoidReason { WrongItem = 0, CustomerCancelled = 1, WrongMethod = 2, Other = 3 };

// Rusak atau kedaluwarsa, Salah barang, Pembeli berubah pikiran, Alasan lain
enum class ReturnReason { Damaged = 0, WrongItem = 1, ChangedMind = 2, Other = 3 };

struct SaleRow
{
    qint64 id = 0;
    int number = 0;
    QDateTime at;
    QString items; // nama barang dipisah koma
    PayMethod method = PayMethod::Cash; // Debt kalau ada bagian yang dikasbon
    Rupiah total = 0;
    bool voided = false;
    QString customer; // hanya untuk kasbon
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
    QString allowedBy; // Pemilik yang mengizinkan; sama kalau Pemilik sendiri yang menerimanya
    ReturnReason reason = ReturnReason::WrongItem;
    QString note;
    Rupiah total = 0;
    QList<ReceiptLine> lines; // dalam satuan dasar, tanpa unitPrice
};

// Semua yang tercetak di struk.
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
    Rupiah tendered = 0; // untuk kasbon: yang dibayar dulu
    Rupiah change = 0;
    Rupiah debt = 0;
    QString customer; // hanya untuk kasbon
    bool copy = false; // cetak ulang: diberi tanda Salinan
    std::optional<QDateTime> voidedAt;
    std::optional<VoidReason> voidReason;
    QString voidNote;
    QString voidedBy;   // yang membatalkan
    QString voidAllowedBy; // Pemilik yang mengizinkan; sama kalau Pemilik sendiri yang membatalkan
    QList<ReceiptReturn> returns; // paling lama dulu
};

struct DaySummary
{
    int count = 0;    // tanpa yang batal
    Rupiah total = 0; // tanpa yang batal
    int voided = 0;
};

QString receiptNumber(int number); // "0001"

class SaleService
{
public:
    SaleService(Database &db, const Clock &clock, const AuthService &auth, const Settings &settings)
        : m_db(db), m_clock(clock), m_auth(auth), m_settings(settings)
    {
    }

    PricedCart price(const Cart &cart) const;
    static Result<void> check(const PricedCart &priced); // barang yang diarsipkan atau stoknya kurang
    Result<void> checkQty(const Cart &cart, qint64 itemId) const;

    // Berhasil semua atau batal semua. Token yang sudah pernah dibayar mengembalikan transaksi yang sama.
    Result<SaleResult> finalize(const Cart &cart, const PaymentInput &payment, const SaleOptions &options, const Actor &actor);

    // Transaksinya tetap tercatat; stok dan nilainya kembali tepat sebesar yang diambil penjualan itu.
    // refund: cara uangnya dikembalikan. Penjualan tunai dan kasbon dikembalikan tunai, lainnya tunai atau transfer.
    Result<void> voidSale(qint64 saleId, VoidReason reason, const QString &note, PayMethod refund, const Actor &actor);

    // Yang akan dikembalikan voidSale(), untuk ditunjukkan dulu.
    Result<Refund> voidPreview(qint64 saleId, PayMethod refund) const;

    QList<SaleRow> list(const QString &day, const QString &text = {}) const; // terbaru dulu
    QDate lastDay() const; // tanggal transaksi paling akhir; bisa besok atau sesudahnya kalau jamnya pernah salah
    std::optional<Receipt> receipt(qint64 saleId) const;
    DaySummary daySummary(const QString &day) const; // hanya untuk Pemilik

private:
    Result<void> checkClock(const SaleOptions &options, const Actor &actor) const;
    std::optional<SaleResult> findByToken(const QString &token) const;
    struct VoidPlan;
    Result<VoidPlan> planVoid(qint64 saleId, PayMethod refund) const;

    Database &m_db;
    const Clock &m_clock;
    const AuthService &m_auth;
    const Settings &m_settings;
};

} // namespace ks
