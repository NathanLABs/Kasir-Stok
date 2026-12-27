#include "core/reports.h"

#include "core/clock.h"

#include <QHash>

#include <algorithm>
#include <numeric>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

Rupiah divide(Rupiah a, qint64 times, qint64 b)
{
    return a < 0 ? -mulDivRound(-a, times, b) : mulDivRound(a, times, b);
}

QVariantList days(const DateRange &range)
{
    return {range.from.toString(Qt::ISODate), range.to.toString(Qt::ISODate)};
}

QDate day(const QString &text)
{
    return QDate::fromString(text, Qt::ISODate);
}

} // namespace

Rupiah ReportSummary::average() const
{
    return sales > 0 ? divide(revenue, 1, sales) : 0;
}

std::optional<int> ReportSummary::profitPermille() const
{
    return revenue > 0 ? std::optional(int(divide(profit, 1000, revenue))) : std::nullopt;
}

ReportSummary ReportService::summary(const DateRange &range) const
{
    ReportSummary s;
    Rupiah cost = 0;
    Query sales(m_db, u"SELECT count(*) - count(v.sale_id), coalesce(sum(CASE WHEN v.sale_id IS NULL THEN s.total END), 0), count(v.sale_id)"
                      " FROM sales s LEFT JOIN voids v ON v.sale_id = s.id WHERE s.day BETWEEN ? AND ?"_s,
                days(range));
    if (sales.next()) {
        s.sales = sales.i32(0);
        s.revenue = sales.i64(1);
        s.voided = sales.i32(2);
    }
    Query costs(m_db, u"SELECT coalesce(sum(l.cost), 0) FROM sales s JOIN sale_lines l ON l.sale_id = s.id WHERE s.day BETWEEN ? AND ?"
                      " AND NOT EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id)"_s,
                days(range));
    if (costs.next())
        cost = costs.i64(0);
    Query back(m_db, u"SELECT coalesce(sum(l.amount), 0), coalesce(sum(l.cost), 0) FROM returns t JOIN return_lines l ON l.return_id = t.id"
                     " WHERE t.day BETWEEN ? AND ?"_s,
               days(range));
    if (back.next()) {
        s.returned = back.i64(0);
        cost -= back.i64(1);
    }
    s.revenue -= s.returned;
    s.profit = s.revenue - cost;
    return s;
}

QList<ReportPoint> ReportService::points(const DateRange &range) const
{
    const int length = range.monthly() ? 7 : 10;
    QHash<QString, ReportPoint> found;
    const auto values = [&] { return QVariantList{length} + days(range); };
    Query sales(m_db, u"SELECT substr(s.day, 1, ?), count(*), sum(s.total) FROM sales s WHERE s.day BETWEEN ? AND ?"
                      " AND NOT EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id) GROUP BY 1"_s,
                values());
    while (sales.next()) {
        auto &p = found[sales.text(0)];
        p.sales = sales.i32(1);
        p.revenue = sales.i64(2);
        p.profit = p.revenue;
    }
    Query costs(m_db, u"SELECT substr(s.day, 1, ?), sum(l.cost) FROM sales s JOIN sale_lines l ON l.sale_id = s.id WHERE s.day BETWEEN ? AND ?"
                      " AND NOT EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id) GROUP BY 1"_s,
                values());
    while (costs.next())
        found[costs.text(0)].profit -= costs.i64(1);
    Query back(m_db, u"SELECT substr(t.day, 1, ?), sum(l.amount), sum(l.cost) FROM returns t JOIN return_lines l ON l.return_id = t.id"
                     " WHERE t.day BETWEEN ? AND ? GROUP BY 1"_s,
               values());
    while (back.next()) {
        auto &p = found[back.text(0)];
        p.revenue -= back.i64(1);
        p.profit -= back.i64(1) - back.i64(2);
    }

    QList<ReportPoint> points;
    if (!range.from.isValid() || !range.to.isValid())
        return points;
    for (auto start = range.from; start <= range.to;) {
        auto p = found.value(start.toString(Qt::ISODate).first(length));
        p.start = start;
        points << p;
        start = range.monthly() ? QDate(start.year(), start.month(), 1).addMonths(1) : start.addDays(1);
    }
    return points;
}

std::array<Rupiah, 4> ReportService::methods(const DateRange &range) const
{
    std::array<Rupiah, 4> amounts{};
    Query paid(m_db, u"SELECT p.method, sum(p.amount) FROM sales s JOIN payments p ON p.sale_id = s.id WHERE s.day BETWEEN ? AND ?"
                     " AND NOT EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id) GROUP BY p.method"_s,
               days(range));
    while (paid.next())
        amounts[size_t(paid.i32(0))] = paid.i64(1);
    Query back(m_db, u"SELECT coalesce(sum(to_cash), 0), coalesce(sum(to_transfer), 0), coalesce(sum(to_debt), 0) FROM returns"
                     " WHERE day BETWEEN ? AND ?"_s,
               days(range));
    if (back.next()) {
        amounts[size_t(PayMethod::Cash)] -= back.i64(0);
        amounts[size_t(PayMethod::Transfer)] -= back.i64(1);
        amounts[size_t(PayMethod::Debt)] -= back.i64(2);
    }
    return amounts;
}

QList<ItemSales> ReportService::items(const DateRange &range, int limit) const
{
    QList<ItemSales> list;
    Query q(m_db, u"SELECT i.id, i.name, b.name, x.qty, x.revenue, x.revenue - x.cost FROM"
                  " (SELECT item, sum(qty) AS qty, sum(revenue) AS revenue, sum(cost) AS cost FROM"
                  " (SELECT l.item_id AS item, l.base_qty AS qty, l.amount - l.discount_share AS revenue, l.cost AS cost"
                  " FROM sales s JOIN sale_lines l ON l.sale_id = s.id WHERE s.day BETWEEN ? AND ?"
                  " AND NOT EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id)"
                  " UNION ALL SELECT l.item_id, -r.base_qty, -r.amount, -r.cost FROM returns t JOIN return_lines r ON r.return_id = t.id"
                  " JOIN sale_lines l ON l.id = r.sale_line_id WHERE t.day BETWEEN ? AND ?)"
                  " GROUP BY item HAVING sum(qty) <> 0 OR sum(revenue) <> 0 OR sum(cost) <> 0) x"
                  " JOIN items i ON i.id = x.item JOIN item_units b ON b.item_id = i.id AND b.is_base = 1"
                  " ORDER BY x.revenue DESC, i.name_key LIMIT ?"_s,
            days(range) + days(range) + QVariantList{limit > 0 ? limit : -1});
    while (q.next())
        list << ItemSales{q.i64(0), q.text(1), q.text(2), q.i64(3), q.i64(4), q.i64(5)};
    return list;
}

QList<LedgerRow> ReportService::ledger(const DateRange &range) const
{
    QList<LedgerRow> rows;
    QList<qint64> times;
    QString lastText;
    QDate lastDate;
    const auto dayOf = [&](const QString &text) {
        if (text != lastText) {
            lastText = text;
            lastDate = day(text);
        }
        return lastDate;
    };
    Query sales(m_db, u"SELECT s.created_at, s.number, s.day, s.total, u.name, (SELECT max(method) FROM payments WHERE sale_id = s.id),"
                      " EXISTS (SELECT 1 FROM voids v WHERE v.sale_id = s.id),"
                      " (SELECT group_concat(item_name, ', ') FROM (SELECT item_name FROM sale_lines WHERE sale_id = s.id ORDER BY position)),"
                      " (SELECT c.name FROM debt_entries d JOIN customers c ON c.id = d.customer_id WHERE d.sale_id = s.id AND d.kind = 0),"
                      " (SELECT coalesce(sum(amount), 0) FROM payments WHERE sale_id = s.id AND method = 3)"
                      " FROM sales s JOIN users u ON u.id = s.user_id WHERE s.day BETWEEN ? AND ? ORDER BY s.day, s.number"_s,
                days(range));
    while (sales.next()) {
        const bool voided = sales.flag(6);
        const Rupiah total = sales.i64(3);
        rows << LedgerRow{voided ? LedgerRow::Kind::Void : LedgerRow::Kind::Sale, fromStored(sales.i64(0)), sales.i32(1), dayOf(sales.text(2)),
                          sales.text(7), PayMethod(sales.i32(5)), sales.text(4), sales.text(8), total, voided ? 0 : total,
                          voided ? 0 : sales.i64(9)};
        times << sales.i64(0);
    }
    Query back(m_db, u"SELECT t.at, s.number, s.day, t.total, u.name, CASE WHEN t.to_debt > 0 THEN 3 WHEN t.to_transfer > 0 THEN 2 ELSE 0 END,"
                     " (SELECT group_concat(item_name, ', ') FROM (SELECT l.item_name FROM return_lines r JOIN sale_lines l ON l.id = r.sale_line_id"
                     " WHERE r.return_id = t.id ORDER BY l.position)),"
                     " (SELECT c.name FROM debt_entries d JOIN customers c ON c.id = d.customer_id WHERE d.sale_id = s.id AND d.kind = 0), t.to_debt"
                     " FROM returns t JOIN sales s ON s.id = t.sale_id JOIN users u ON u.id = t.user_id WHERE t.day BETWEEN ? AND ? ORDER BY t.id"_s,
               days(range));
    while (back.next()) {
        rows << LedgerRow{LedgerRow::Kind::Return, fromStored(back.i64(0)), back.i32(1), dayOf(back.text(2)), back.text(6), PayMethod(back.i32(5)),
                          back.text(4), back.text(7), -back.i64(3), -back.i64(3), -back.i64(8)};
        times << back.i64(0);
    }
    // membandingkan QDateTime satu per satu terlalu lambat
    QList<qsizetype> order(rows.size());
    std::iota(order.begin(), order.end(), 0);
    std::stable_sort(order.begin(), order.end(), [&](qsizetype a, qsizetype b) { return times[a] < times[b]; });
    QList<LedgerRow> sorted;
    sorted.reserve(rows.size());
    for (const auto i : order)
        sorted << std::move(rows[i]);
    return sorted;
}

QList<std::pair<int, QDate>> ReportService::lateReturns(const QDate &date) const
{
    QList<std::pair<int, QDate>> list;
    const auto key = date.toString(Qt::ISODate);
    Query q(m_db, u"SELECT DISTINCT s.number, s.day FROM returns t JOIN sales s ON s.id = t.sale_id WHERE t.day = ? AND s.day <> ? ORDER BY s.day, s.number"_s, {key, key});
    while (q.next())
        list << std::pair(q.i32(0), day(q.text(1)));
    return list;
}

QList<QDate> ReportService::changedMonths(const QDateTime &since) const
{
    QList<QDate> months;
    const auto from = toStored(since);
    Query q(m_db, u"SELECT substr(day, 1, 7) FROM sales WHERE created_at >= ? UNION SELECT substr(day, 1, 7) FROM returns WHERE at >= ?"
                  " UNION SELECT substr(s.day, 1, 7) FROM voids v JOIN sales s ON s.id = v.sale_id WHERE v.at >= ? ORDER BY 1"_s,
            {from, from, from});
    while (q.next())
        months << day(q.text(0) + u"-01"_s);
    return months;
}

DataTrace ReportService::trace() const
{
    Query q(m_db, u"SELECT (SELECT at FROM stock_moves ORDER BY id LIMIT 1), id, at FROM stock_moves ORDER BY id DESC LIMIT 1"_s);
    return q.next() ? DataTrace{q.i64(0), q.i64(1), q.i64(2)} : DataTrace();
}

bool ReportService::contains(const DataTrace &older) const
{
    return Query(m_db, u"SELECT 1 FROM stock_moves WHERE id = ? AND at = ?"_s, {older.lastId, older.lastAt}).next();
}

QDate ReportService::lastDay() const
{
    Query q(m_db, u"SELECT max(day) FROM (SELECT max(day) AS day FROM sales UNION ALL SELECT max(day) FROM returns)"_s);
    return q.next() ? day(q.text(0)) : QDate();
}

} // namespace ks
