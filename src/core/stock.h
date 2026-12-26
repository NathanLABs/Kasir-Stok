#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"
#include "core/quantity.h"

namespace ks {

class AuthService;

enum class MoveKind { In = 0, Sale = 1, Void = 2, Return = 3, Correction = 4 };

enum class CorrectionReason { Damaged = 0, Lost = 1, Expired = 2, Miscount = 3, OwnUse = 4, Other = 5 };

struct StockMove
{
    qint64 id = 0;
    qint64 itemId = 0;
    QString itemName;
    QDateTime at;
    MoveKind kind = MoveKind::In;
    Milli qty = 0;
    Rupiah value = 0;
    Milli balance = 0;
    QString unitName;
    std::optional<int> saleNumber;
    QDate saleDay;
    std::optional<CorrectionReason> reason;
    QString note;
    QString userName;
    QString approvedByName;
};

struct MoveFilter
{
    std::optional<qint64> itemId = {};
    std::optional<MoveKind> kind = {};
    QString fromDay = {};
    QString toDay = {};
    QString text = {};
};

struct MoveRequest
{
    qint64 itemId = 0;
    MoveKind kind = MoveKind::In;
    Milli qty = 0;
    std::optional<Rupiah> value = {};
    std::optional<qint64> saleId = {};
    std::optional<int> reason = {};
    QString note = {};
};

// stok hanya boleh berubah lewat sini, di dalam Transaction
Result<Rupiah> applyMove(Database &db, const Clock &clock, const MoveRequest &request, const Actor &actor);

// retur rusak: masuk lalu keluar lagi, stok dan modalnya tidak berubah
Result<void> applyDamaged(Database &db, const Clock &clock, const MoveRequest &request, const Actor &actor);
// barang baru yang stoknya masih kosong
Result<void> rememberCost(Database &db, qint64 itemId, Rupiah unitCost);

struct ReceivePreview
{
    Milli stockQty = 0;
    Rupiah averageCost = 0;
};

class StockService
{
public:
    StockService(Database &db, const Clock &clock, const AuthService &auth) : m_db(db), m_clock(clock), m_auth(auth) {}

    Result<void> receive(qint64 itemId, qint64 unitId, Milli qty, Rupiah totalCost, const Actor &actor);
    std::optional<ReceivePreview> previewReceive(qint64 itemId, qint64 unitId, Milli qty, Rupiah totalCost) const;
    Result<void> correctTo(qint64 itemId, Milli actual, CorrectionReason reason, const QString &note,
                           std::optional<Rupiah> unitCost, const Actor &actor);
    QList<StockMove> history(const MoveFilter &filter, int limit = 200, int offset = 0) const;

private:
    Result<Milli> baseQty(qint64 itemId, qint64 unitId, Milli qty) const;

    Database &m_db;
    const Clock &m_clock;
    const AuthService &m_auth;
};

} // namespace ks
