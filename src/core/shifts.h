#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"
#include "core/money.h"

namespace ks {

enum class CashKind { Sale = 0, Installment = 1, In = 2, Out = 3, Void = 4, Return = 5 };

struct CashRequest
{
    CashKind kind = CashKind::Sale;
    Rupiah amount = 0; // minus = keluar dari laci
    std::optional<qint64> saleId = {};
    std::optional<qint64> returnId = {};
    std::optional<qint64> customerId = {};
    QString note = {};
};

// uang tunai hanya boleh lewat sini, di dalam Transaction
Result<void> applyCash(Database &db, const Clock &clock, const CashRequest &request, const Actor &actor);

struct CashMove
{
    qint64 id = 0;
    QDateTime at;
    CashKind kind = CashKind::In;
    Rupiah amount = 0;
    QString note;
    QString userName;
};

struct Shift
{
    qint64 id = 0;
    QDateTime openedAt;
    QString openedBy;
    Rupiah opening = 0;
    std::optional<QDateTime> closedAt;
    QString closedBy;
    Rupiah expected = 0;
    Rupiah counted = 0;
    int counts = 0;
    QString note;

    Rupiah difference() const { return counted - expected; }
};

struct ShiftTotals
{
    Rupiah opening = 0;
    Rupiah sales = 0;
    Rupiah installments = 0;
    Rupiah in = 0;
    Rupiah out = 0;
    Rupiah refunds = 0;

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
    QList<Shift> closed(int limit = 60) const;

    bool wantsOpening() const;
    Result<void> skipOpening(); // hari ini jangan ditanya lagi
    Result<qint64> open(Rupiah opening, const Actor &actor);
    Result<void> addCash(CashKind kind, Rupiah amount, const QString &note, const Actor &actor);
    QList<CashMove> handMoves(qint64 shiftId) const;

    // tiap lihat selisih dicatat
    Result<ShiftCount> count(Rupiah counted, const Actor &actor);
    // kalau beda, ada uang masuk atau keluar sejak dihitung
    Result<void> close(Rupiah counted, Rupiah seenExpected, const QString &note, const Actor &actor);

    ShiftTotals totals(qint64 shiftId) const;

private:
    Database &m_db;
    const Clock &m_clock;
};

} // namespace ks
