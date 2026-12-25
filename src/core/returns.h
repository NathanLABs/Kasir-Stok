#pragma once

#include "core/customers.h"
#include "core/sales.h"

namespace ks {

// Satu baris transaksi dan berapa yang masih bisa diretur. Banyaknya dalam satuan dasar, supaya sebagian isi dus bisa
// dikembalikan.
struct ReturnableLine
{
    qint64 saleLineId = 0;
    QString itemName;
    QString soldAs; // "1 dus"
    SellKind kind = SellKind::Count;
    QString baseUnit;
    Milli baseQty = 0;
    Milli returnedQty = 0;
    Rupiah net = 0; // harganya setelah diskon
    Rupiah returnedAmount = 0;
};

struct ReturnLine
{
    qint64 saleLineId = 0;
    Milli baseQty = 0;
};

struct ReturnInput
{
    qint64 saleId = 0;
    QList<ReturnLine> lines;
    ReturnReason reason = ReturnReason::WrongItem;
    QString note = {};
    PayMethod refund = PayMethod::Cash; // Tunai atau Transfer; penjualan kasbon selalu memotong kasbon dulu, lalu tunai
};

class ReturnService
{
public:
    ReturnService(Database &db, const Clock &clock, const AuthService &auth) : m_db(db), m_clock(clock), m_auth(auth) {}

    QList<ReturnableLine> lines(qint64 saleId) const;
    // Uang yang akan dikembalikan save(), untuk ditunjukkan dulu.
    Result<Refund> preview(const ReturnInput &input) const;
    // Stok, uang, dan kasbonnya kembali sekaligus, atau tidak sama sekali. Barang yang rusak langsung dicatat keluar lagi.
    Result<Refund> save(const ReturnInput &input, const Actor &actor);

private:
    struct Plan;
    Result<Plan> plan(const ReturnInput &input) const;

    Database &m_db;
    const Clock &m_clock;
    const AuthService &m_auth;
};

} // namespace ks
