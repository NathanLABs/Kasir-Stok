#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"
#include "core/money.h"

namespace ks {

// Penjualan, Cicilan, Uang masuk, Uang keluar, Batal, Retur
enum class CashKind { Sale = 0, Installment = 1, In = 2, Out = 3, Void = 4, Return = 5 };

struct CashRequest
{
    CashKind kind = CashKind::Sale;
    Rupiah amount = 0; // negatif: keluar dari laci
    std::optional<qint64> saleId = {};
    std::optional<qint64> returnId = {};
    std::optional<qint64> customerId = {};
    QString note = {};
};

// Satu-satunya jalan uang tunai masuk atau keluar laci. Masuk ke kasir yang sedang dibuka; kalau belum ada yang dibuka,
// tetap tercatat tanpa kasir. Nol tidak dicatat. Harus dipanggil di dalam Transaction milik tindakannya.
Result<void> applyCash(Database &db, const Clock &clock, const CashRequest &request, const Actor &actor);

struct CashMove
{
    qint64 id = 0;
    QDateTime at;
    CashKind kind = CashKind::In;
    Rupiah amount = 0; // negatif: keluar
    QString note;
    QString userName;
};

// Dari Buka kasir sampai Tutup kasir. Hanya satu yang bisa terbuka.
struct Shift
{
    qint64 id = 0;
    QDateTime openedAt;
    QString openedBy;
    Rupiah opening = 0;
    std::optional<QDateTime> closedAt;
    QString closedBy;
    Rupiah expected = 0; // yang masih terbuka: sampai sekarang
    Rupiah counted = 0;
    int counts = 0; // berapa kali dihitung dengan selisih yang sudah terlihat
    QString note;

    Rupiah difference() const { return counted - expected; } // negatif: kurang
};

// Rincian isi laci, hanya untuk Pemilik. out dan refunds ditulis positif.
struct ShiftTotals
{
    Rupiah opening = 0;
    Rupiah sales = 0;
    Rupiah installments = 0;
    Rupiah in = 0;
    Rupiah out = 0;
    Rupiah refunds = 0; // karena pembatalan dan retur

    Rupiah expected() const { return opening + sales + installments + in - out - refunds; }
};

struct ShiftCount
{
    Rupiah expected = 0;
    Rupiah difference = 0;
};

class ShiftService
{
public:
    ShiftService(Database &db, const Clock &clock) : m_db(db), m_clock(clock) {}

    std::optional<Shift> current() const;
    std::optional<Shift> shift(qint64 id) const;
    QList<Shift> closed(int limit = 60) const; // terbaru dulu

    Result<qint64> open(Rupiah opening, const Actor &actor);
    // kind: In atau Out. amount selalu positif.
    Result<void> addCash(CashKind kind, Rupiah amount, const QString &note, const Actor &actor);
    QList<CashMove> handMoves(qint64 shiftId) const; // uang masuk dan keluar yang dicatat sendiri, paling lama dulu

    // Selisihnya baru terlihat setelah menghitung, dan setiap kali melihatnya dicatat.
    Result<ShiftCount> count(Rupiah counted, const Actor &actor);
    // seenExpected: yang ditampilkan count(). Berbeda berarti ada uang yang masuk atau keluar sejak dihitung.
    Result<void> close(Rupiah counted, Rupiah seenExpected, const QString &note, const Actor &actor);

    ShiftTotals totals(qint64 shiftId) const;

private:
    Database &m_db;
    const Clock &m_clock;
};

} // namespace ks
