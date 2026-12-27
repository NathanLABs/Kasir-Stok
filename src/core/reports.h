#pragma once

#include "core/database.h"
#include "core/money.h"
#include "core/paymethod.h"

#include <QDateTime>

#include <array>

namespace ks {

struct DateRange
{
    QDate from;
    QDate to;

    bool monthly() const { return from.daysTo(to) >= 31; } // lebih dari sebulan ditampilkan per bulan
    bool operator==(const DateRange &) const = default;
};

struct ReportSummary
{
    Rupiah revenue = 0;  // sudah dikurangi retur
    Rupiah profit = 0;
    Rupiah returned = 0;
    int sales = 0;
    int voided = 0;

    Rupiah average() const;
    std::optional<int> profitPermille() const;
};

struct ReportPoint
{
    QDate start;
    Rupiah revenue = 0;
    Rupiah profit = 0;
    int sales = 0;
};

struct ItemSales
{
    qint64 itemId = 0;
    QString name;
    QString unit;
    Milli qty = 0;
    Rupiah revenue = 0;
    Rupiah profit = 0;
};

struct LedgerRow
{
    enum class Kind { Sale, Void, Return };

    Kind kind = Kind::Sale;
    QDateTime at;
    int number = 0;
    QDate saleDay;
    QString items;
    PayMethod method = PayMethod::Cash;
    QString cashier;
    QString customer;
    Rupiah total = 0;
    Rupiah revenue = 0; // batal = 0, retur = minus
    Rupiah debt = 0;    // bagian omzetnya yang masuk kasbon
};

// gerakan stok pertama dan terakhir, untuk tahu apakah datanya diganti dengan cadangan
struct DataTrace
{
    qint64 firstAt = 0;
    qint64 lastId = 0;
    qint64 lastAt = 0;
};

class ReportService
{
public:
    explicit ReportService(const Database &db) : m_db(db) {}

    ReportSummary summary(const DateRange &range) const;
    QList<ReportPoint> points(const DateRange &range) const;
    std::array<Rupiah, 4> methods(const DateRange &range) const;
    QList<ItemSales> items(const DateRange &range, int limit = 0) const;
    QList<LedgerRow> ledger(const DateRange &range) const;
    // struk dari hari lain yang barangnya kembali hari itu
    QList<std::pair<int, QDate>> lateReturns(const QDate &day) const;
    QDate lastDay() const;
    // bulan yang laporannya berubah sejak waktu itu, misalnya karena pembatalan
    QList<QDate> changedMonths(const QDateTime &since) const;
    DataTrace trace() const;
    bool contains(const DataTrace &older) const;

private:
    const Database &m_db;
};

} // namespace ks
