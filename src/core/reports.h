#pragma once

#include "core/database.h"
#include "core/money.h"
#include "core/paymethod.h"

#include <QDateTime>

#include <array>

namespace ks {

// Dari tanggal pertama sampai tanggal terakhir, keduanya termasuk.
struct DateRange
{
    QDate from;
    QDate to;

    bool monthly() const { return from.daysTo(to) >= 31; } // lebih dari 31 hari dilihat per bulan
    bool operator==(const DateRange &) const = default;
};

struct ReportSummary
{
    Rupiah revenue = 0;  // penjualan setelah diskon, dikurangi retur di tanggal returnya
    Rupiah profit = 0;   // omzet dikurangi modal barang yang terjual
    Rupiah returned = 0; // sudah dikurangkan dari omzet
    int sales = 0;       // tanpa yang batal
    int voided = 0;

    Rupiah average() const;                  // rata-rata belanja; bisa minus kalau returnya lebih besar
    std::optional<int> profitPermille() const; // kosong kalau omzetnya nol atau minus
};

// Satu hari, atau satu bulan kalau rentangnya panjang.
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
    QString name; // namanya sekarang
    QString unit; // satuan dasar
    Milli qty = 0;
    Rupiah revenue = 0;
    Rupiah profit = 0;
};

// Daftar transaksi. Retur punya barisnya sendiri di tanggal returnya, jadi jumlah revenue selalu sama dengan omzet.
struct LedgerRow
{
    enum class Kind { Sale, Void, Return };

    Kind kind = Kind::Sale;
    QDateTime at;
    int number = 0; // untuk retur: nomor transaksi asalnya
    QDate saleDay;
    QString items;
    PayMethod method = PayMethod::Cash;
    QString cashier;
    QString customer;
    Rupiah total = 0;
    Rupiah revenue = 0; // yang batal nol, yang retur minus
};

// Semua angka penjualan untuk Riwayat, Laporan, dan ekspor. Hanya untuk Pemilik.
class ReportService
{
public:
    explicit ReportService(const Database &db) : m_db(db) {}

    ReportSummary summary(const DateRange &range) const;
    QList<ReportPoint> points(const DateRange &range) const; // termasuk hari yang kosong
    std::array<Rupiah, 4> methods(const DateRange &range) const; // menurut PayMethod; jumlahnya sama dengan omzet
    QList<ItemSales> items(const DateRange &range, int limit = 0) const; // omzet terbesar dulu; 0: semua
    QList<LedgerRow> ledger(const DateRange &range) const; // menurut waktu
    QDate lastDay() const; // tanggal penjualan atau retur paling akhir

private:
    const Database &m_db;
};

} // namespace ks
