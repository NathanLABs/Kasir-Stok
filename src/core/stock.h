#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"
#include "core/quantity.h"

namespace ks {

class AuthService;

enum class MoveKind { In = 0, Sale = 1, Void = 2, Return = 3, Correction = 4 };

// Rusak, Hilang, Kedaluwarsa, Salah hitung, Dipakai sendiri, Lainnya
enum class CorrectionReason { Damaged = 0, Lost = 1, Expired = 2, Miscount = 3, OwnUse = 4, Other = 5 };

struct StockMove
{
    qint64 id = 0;
    qint64 itemId = 0;
    QString itemName;
    QDateTime at;
    MoveKind kind = MoveKind::In;
    Milli qty = 0;    // negatif: keluar
    Rupiah value = 0; // negatif: keluar
    Milli balance = 0;
    QString unitName; // satuan dasar
    std::optional<int> saleNumber;
    std::optional<CorrectionReason> reason;
    QString note;
    QString userName;
    QString approvedByName;
};

struct MoveFilter
{
    std::optional<qint64> itemId = {};
    std::optional<MoveKind> kind = {};
    QString fromDay = {}; // "2026-12-23", kosong: tanpa batas
    QString toDay = {};
    QString text = {}; // bagian dari nama barang
};

struct MoveRequest
{
    qint64 itemId = 0;
    MoveKind kind = MoveKind::In;
    Milli qty = 0;                    // negatif: keluar
    std::optional<Rupiah> value = {}; // wajib untuk yang masuk; untuk yang keluar dihitung dari modal rata-rata
    std::optional<qint64> saleId = {};
    std::optional<int> reason = {};
    QString note = {};
};

// Satu-satunya jalan mengubah stok. Mengembalikan nilai yang berpindah sebagai angka positif.
// Harus dipanggil di dalam Transaction, dan izinnya sudah diperiksa pemanggil.
Result<Rupiah> applyMove(Database &db, const Clock &clock, const MoveRequest &request, const Actor &actor);

struct ReceivePreview
{
    Milli stockQty = 0;
    Rupiah averageCost = 0;
};

class StockService
{
public:
    StockService(Database &db, const Clock &clock, const AuthService &auth) : m_db(db), m_clock(clock), m_auth(auth) {}

    // qty dalam satuan yang dipilih; totalCost untuk semuanya.
    Result<void> receive(qint64 itemId, qint64 unitId, Milli qty, Rupiah totalCost, const Actor &actor);
    // Hasil receive() kalau disimpan sekarang. Kosong kalau isiannya belum benar.
    std::optional<ReceivePreview> previewReceive(qint64 itemId, qint64 unitId, Milli qty, Rupiah totalCost) const;
    // actual adalah jumlah sebenarnya di rak. unitCost hanya dipakai kalau barang belum pernah punya modal.
    Result<void> correctTo(qint64 itemId, Milli actual, CorrectionReason reason, const QString &note,
                           std::optional<Rupiah> unitCost, const Actor &actor);
    QList<StockMove> history(const MoveFilter &filter, int limit = 200, int offset = 0) const; // terbaru dulu

private:
    Result<Milli> baseQty(qint64 itemId, qint64 unitId, Milli qty) const; // isi satuannya dikali banyaknya

    Database &m_db;
    const Clock &m_clock;
    const AuthService &m_auth;
};

} // namespace ks
