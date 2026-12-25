#pragma once

#include "core/actor.h"
#include "core/clock.h"
#include "core/database.h"
#include "core/money.h"
#include "core/paymethod.h"

namespace ks {

class AuthService;

struct Customer
{
    qint64 id = 0;
    QString name;
    QString phone;                  // boleh kosong
    Rupiah debt = 0;                // sisa kasbonnya
    std::optional<QDateTime> lastAt; // kasbon atau cicilan terakhir
};

// Belanja, Cicilan, Batal, Retur, Dikembalikan (cicilan yang kembali tunai), Koreksi
enum class DebtKind { Sale = 0, Installment = 1, Void = 2, Return = 3, Refund = 4, Correction = 5 };

struct DebtRequest
{
    qint64 customerId = 0;
    DebtKind kind = DebtKind::Sale;
    Rupiah amount = 0; // negatif: kasbonnya berkurang
    std::optional<qint64> saleId = {};
    std::optional<qint64> returnId = {};
    std::optional<PayMethod> method = {}; // cara bayar cicilan
    QString note = {};
};

// Satu-satunya jalan kasbon berubah. Sisanya tidak pernah minus, dan nol tidak dicatat. Harus dipanggil di dalam
// Transaction milik tindakannya, dan izinnya sudah diperiksa pemanggil.
Result<void> applyDebt(Database &db, const Clock &clock, const DebtRequest &request, const Actor &actor);

Rupiah debtOf(const Database &db, qint64 customerId); // sisa kasbon

// Satu belanja kasbon, atau satu kasbon lama yang dimasukkan lewat koreksi.
struct DebtItem
{
    std::optional<qint64> saleId;
    Rupiah open = 0;     // belum dibayar
    Rupiah paid = 0;     // sudah dibayar lewat cicilan
    Rupiah forgiven = 0; // dikoreksi turun: tidak ditagih lagi, tapi tidak pernah dibayar
};

// Dihitung ulang dari buku kasbonnya, paling lama dulu. Cicilan dan koreksi turun melunasi yang paling lama dulu.
QList<DebtItem> debtItems(const Database &db, qint64 customerId);

// Pembagian uang untuk barang kasbon yang kembali. Jumlah keempatnya sama dengan nilai barangnya.
struct DebtSplit
{
    Rupiah debt = 0;         // sisa kasbonnya berkurang
    Rupiah forgiven = 0;     // dulu diikhlaskan, jadi tidak ada uang yang kembali
    Rupiah installments = 0; // cicilan yang dikembalikan tunai
    Rupiah down = 0;         // uang muka yang dikembalikan tunai
};

// Barang seharga amount dari satu belanja kasbon kembali. Kasbonnya dipotong dulu; yang keluar sebagai uang tunai hanya
// yang benar-benar pernah dibayar untuk belanja itu.
DebtSplit splitDebt(const Database &db, qint64 customerId, qint64 saleId, Rupiah amount);
// Catat pembagian itu di buku kasbon. kind: Void atau Return. Harus dipanggil di dalam Transaction.
Result<void> applyDebtSplit(Database &db, const Clock &clock, const DebtSplit &split, qint64 customerId, qint64 saleId,
                            std::optional<qint64> returnId, DebtKind kind, const Actor &actor);

struct DebtEntry
{
    qint64 id = 0;
    QDateTime at;
    DebtKind kind = DebtKind::Sale;
    Rupiah amount = 0;
    std::optional<int> saleNumber;
    QString saleDay; // "2026-12-23"
    std::optional<PayMethod> method;
    QString note;
    QString userName;
    QString approvedByName;
};

class CustomerService
{
public:
    CustomerService(Database &db, const Clock &clock, const AuthService &auth) : m_db(db), m_clock(clock), m_auth(auth) {}

    // Yang masih punya kasbon dulu, lalu urut nama. Semua kata harus ada di nama atau teleponnya.
    QList<Customer> list(const QString &text = {}) const;
    std::optional<Customer> customer(qint64 id) const;
    Result<qint64> save(const Customer &draft, const Actor &actor); // id 0: pelanggan baru

    // Mengembalikan sisa kasbonnya.
    Result<Rupiah> payInstallment(qint64 id, Rupiah amount, PayMethod method, const Actor &actor);
    // actual adalah kasbon yang sebenarnya. Hanya Pemilik. Kalau turun, selisihnya tidak ditagih lagi; uang yang benar-benar
    // diterima dicatat lewat payInstallment.
    Result<void> correctDebt(qint64 id, Rupiah actual, const QString &note, const Actor &actor);

    QList<DebtEntry> entries(qint64 id, int limit = 200, int offset = 0) const; // terbaru dulu

private:
    Database &m_db;
    const Clock &m_clock;
    const AuthService &m_auth;
};

} // namespace ks
