#include "app/google/sheetwriter.h"

#include "app/google/client.h"

#include <QCoreApplication>
#include <QRegularExpression>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kFirstTab = 7001; // nomor lembar milik Kasir Stok, lembar lain tidak disentuh
constexpr qsizetype kBatchBytes = 1'400'000; // Google menyarankan paling banyak 2 MB
constexpr qsizetype kLongestCell = 40'000;   // batasnya 50.000 huruf
constexpr int kEpoch = 2'415'019;            // tanggal 0 di Google Sheets: 30 Desember 1899

struct WriterText
{
    Q_DECLARE_TR_FUNCTIONS(GoogleSheets)
};

QJsonObject valueOf(const Cell &cell)
{
    switch (cell.kind) {
    case Cell::Kind::Empty: return {};
    case Cell::Kind::Text: return {{u"stringValue"_s, cell.text.left(kLongestCell)}};
    case Cell::Kind::Count:
    case Cell::Kind::Money: return {{u"numberValue"_s, cell.number}};
    case Cell::Kind::Quantity: return {{u"numberValue"_s, double(cell.number) / 1000}};
    case Cell::Kind::Date: return {{u"numberValue"_s, cell.number - kEpoch}};
    case Cell::Kind::Time: return {{u"numberValue"_s, double(cell.number) / 86'400}};
    }
    return {};
}

QJsonObject formatOf(Cell::Kind kind)
{
    const auto format = [](const QString &type, const QString &pattern) {
        return QJsonObject{{u"userEnteredFormat"_s, QJsonObject{{u"numberFormat"_s, QJsonObject{{u"type"_s, type}, {u"pattern"_s, pattern}}}}}};
    };
    switch (kind) {
    case Cell::Kind::Count:
    case Cell::Kind::Money: return format(u"NUMBER"_s, u"#,##0"_s);
    case Cell::Kind::Date: return format(u"DATE"_s, u"dd/mm/yyyy"_s);
    case Cell::Kind::Time: return format(u"TIME"_s, u"hh:mm"_s);
    default: return {};
    }
}

QJsonObject rangeOf(int tab, qsizetype top, qsizetype bottom, qsizetype left, qsizetype right)
{
    return {{u"sheetId"_s, tab}, {u"startRowIndex"_s, top}, {u"endRowIndex"_s, bottom}, {u"startColumnIndex"_s, left}, {u"endColumnIndex"_s, right}};
}

int widthOf(const SheetTable &table, qsizetype column)
{
    auto longest = table.headers[column].size() + 2;
    for (qsizetype i = 0; i < qMin<qsizetype>(table.rows.size(), 500); ++i)
        longest = qMax(longest, table.rows[i].value(column).kind == Cell::Kind::Text ? table.rows[i][column].text.size() : 12);
    return int(qBound(qsizetype(80), longest * 8 + 16, qsizetype(360)));
}

QString markOf()
{
    return WriterText::tr("(belum lengkap)") + u' ';
}

QString unmarked(QString title)
{
    for (const auto &mark : {u"(belum lengkap) "_s, u"(incomplete) "_s, markOf()}) {
        if (title.startsWith(mark))
            title.remove(0, mark.size());
    }
    return title;
}

QJsonObject renameFile(const QString &title)
{
    return {{u"updateSpreadsheetProperties"_s, QJsonObject{{u"properties"_s, QJsonObject{{u"title"_s, title}}}, {u"fields"_s, u"title"_s}}}};
}

QJsonObject grow(int tab, const QString &dimension, qsizetype length)
{
    return {{u"appendDimension"_s, QJsonObject{{u"sheetId"_s, tab}, {u"dimension"_s, dimension}, {u"length"_s, length}}}};
}

} // namespace

SheetWriter::SheetWriter(const GoogleConfig &config, GoogleClient &client) : m_config(config), m_client(client) {}

SheetWriter::~SheetWriter() = default;

QJsonObject SheetWriter::newTab(const Tab &tab, int index)
{
    return {{u"properties"_s, QJsonObject{{u"sheetId"_s, tab.id}, {u"title"_s, tab.title}, {u"index"_s, index},
                                          {u"gridProperties"_s, QJsonObject{{u"rowCount"_s, tab.rows}, {u"columnCount"_s, tab.columns}}}}}};
}

void SheetWriter::start(const SheetJob &job, Created created, Done done)
{
    stop();
    m_job = job;
    m_created = std::move(created);
    m_done = std::move(done);
    m_restarts = 0;
    m_fresh = false;
    if (m_job.file.isEmpty())
        create(true);
    else
        look();
}

void SheetWriter::stop()
{
    ++m_round;
    m_done = nullptr;
    m_created = nullptr;
    m_batch = {};
    m_job = {};
}

void SheetWriter::finish(const Result<QString> &result)
{
    const auto done = std::exchange(m_done, nullptr);
    stop();
    if (done)
        done(result);
}

QUrl SheetWriter::fileUrl(const QString &more) const
{
    return QUrl(m_config.sheets.toString() + u'/' + m_job.file + more);
}

template <class Then>
void SheetWriter::call(const QByteArray &verb, const QUrl &url, const QJsonObject &body, bool once, Then then)
{
    m_client.call(verb, url, body, [this, round = m_round, then](const Result<QJsonObject> &answer) {
        if (round == m_round)
            then(answer);
    }, once ? GoogleClient::Repeat::Never : GoogleClient::Repeat::Safe);
}

// file di tempat sampah masih bisa ditulisi, tapi tidak akan ditemukan Pemilik
void SheetWriter::look()
{
    call("GET", QUrl(m_config.drive.toString() + u"/files/"_s + m_job.file + u"?fields=trashed"_s), {}, false, [this](const Result<QJsonObject> &answer) {
        const bool gone = answer.ok() ? answer.value()["trashed"_L1].toBool() : answer.error().code == ErrorCode::GoogleGone;
        if (gone)
            return create(true);
        if (!answer.ok() && answer.error().code != ErrorCode::GoogleRefused)
            return finish(answer.error());
        inspect();
    });
}

void SheetWriter::create(bool withLocale)
{
    m_job.file.clear();
    m_fresh = true;
    QJsonArray sheets;
    QList<Tab> tabs;
    for (int i = 0; i < m_job.tables.size(); ++i) {
        const auto &table = m_job.tables[i];
        tabs << Tab{kFirstTab + i, table.name, int(qMax<qsizetype>(table.rows.size() + 1, 100)), int(qMax<qsizetype>(table.headers.size(), 8))};
        sheets << newTab(tabs.last(), i);
    }
    QJsonObject properties{{u"title"_s, markOf() + m_job.title}};
    if (withLocale)
        properties[u"locale"_s] = u"id_ID"_s; // supaya angkanya 1.500.000
    call("POST", m_config.sheets, {{u"properties"_s, properties}, {u"sheets"_s, sheets}}, true, [this, withLocale, tabs](const Result<QJsonObject> &answer) {
        if (!answer.ok()) {
            if (withLocale && answer.error().code == ErrorCode::GoogleRefused)
                return create(false);
            return finish(answer.error());
        }
        m_job.file = answer.value()["spreadsheetId"_L1].toString();
        static const QRegularExpression valid(u"^[A-Za-z0-9_-]+$"_s);
        if (!valid.match(m_job.file).hasMatch())
            return finish(Error{ErrorCode::GoogleRefused, {}, u"nomor file tidak wajar"_s});
        if (m_created)
            m_created(m_job.file);
        prepare(tabs, markOf() + m_job.title);
    });
}

void SheetWriter::inspect()
{
    const auto fields = u"?fields=properties.title,sheets.properties(sheetId,title,gridProperties(rowCount,columnCount))"_s;
    call("GET", fileUrl(fields), {}, false, [this](const Result<QJsonObject> &answer) {
        if (!answer.ok())
            return answer.error().code == ErrorCode::GoogleGone ? create(true) : finish(answer.error());
        const auto title = answer.value()["properties"_L1]["title"_L1].toString();
        // laporan lain yang ternyata sudah lengkap, hanya jawabannya yang hilang
        if (!m_job.keepTitle && title != m_job.title && unmarked(title) == title)
            return create(true);
        QList<Tab> tabs;
        for (const auto &sheet : answer.value()["sheets"_L1].toArray()) {
            const auto p = sheet["properties"_L1];
            const auto grid = p["gridProperties"_L1];
            tabs << Tab{p["sheetId"_L1].toInt(), p["title"_L1].toString(), grid["rowCount"_L1].toInt(), grid["columnCount"_L1].toInt()};
        }
        prepare(tabs, title);
    });
}

void SheetWriter::prepare(const QList<Tab> &tabs, const QString &title)
{
    m_batch = {};
    m_size = 0;
    m_table = m_row = 0;
    m_closed = false;
    m_shownTitle = title;
    m_finalTitle = m_job.keepTitle && !m_fresh ? unmarked(title) : m_job.title;

    QStringList names;
    for (const auto &tab : tabs)
        names << tab.title.toCaseFolded();
    for (int i = 0; i < m_job.tables.size(); ++i) {
        const auto &table = m_job.tables[i];
        const int id = kFirstTab + i;
        const auto rows = qMax<qsizetype>(table.rows.size() + 1, 2), columns = table.headers.size();
        const auto known = std::ranges::find_if(tabs, [id](const Tab &tab) { return tab.id == id; });
        const auto own = known == tabs.end() ? QString() : known->title.toCaseFolded();
        auto name = table.name;
        for (int n = 2; name.toCaseFolded() != own && names.contains(name.toCaseFolded()); ++n)
            name = table.name + u' ' + QString::number(n);
        if (known == tabs.end()) {
            add({{u"addSheet"_s, newTab({id, name, int(qMax<qsizetype>(rows, 100)), int(qMax<qsizetype>(columns, 8))}, i)}}, 200);
        } else {
            if (known->rows < rows)
                add(grow(id, u"ROWS"_s, rows - known->rows), 100);
            if (known->columns < columns)
                add(grow(id, u"COLUMNS"_s, columns - known->columns), 100);
            if (known->title != name)
                add({{u"updateSheetProperties"_s, QJsonObject{{u"properties"_s, QJsonObject{{u"sheetId"_s, id}, {u"title"_s, name}}}, {u"fields"_s, u"title"_s}}}}, 150);
        }
        names << name.toCaseFolded();
        // kolom di sebelah kanan boleh dipakai Pemilik untuk catatan sendiri
        add({{u"updateCells"_s, QJsonObject{{u"range"_s, QJsonObject{{u"sheetId"_s, id}, {u"startColumnIndex"_s, 0}, {u"endColumnIndex"_s, columns}}},
                                            {u"fields"_s, u"userEnteredValue,userEnteredFormat.numberFormat"_s}}}}, 200);
        add({{u"repeatCell"_s, QJsonObject{{u"range"_s, rangeOf(id, 0, 1, 0, columns)},
                                           {u"cell"_s, QJsonObject{{u"userEnteredFormat"_s, QJsonObject{{u"textFormat"_s, QJsonObject{{u"bold"_s, true}}}}}}},
                                           {u"fields"_s, u"userEnteredFormat.textFormat"_s}}}}, 250);
        add({{u"updateSheetProperties"_s, QJsonObject{{u"properties"_s, QJsonObject{{u"sheetId"_s, id}, {u"gridProperties"_s, QJsonObject{{u"frozenRowCount"_s, 1}}}}},
                                                      {u"fields"_s, u"gridProperties.frozenRowCount"_s}}}}, 150);
        for (qsizetype column = 0; column < columns; ++column) {
            // jenis yang sama berurutan cukup satu perintah
            for (qsizetype from = 0; from < table.rows.size();) {
                const auto kind = table.rows[from].value(column).kind;
                auto to = from + 1;
                while (to < table.rows.size() && (table.rows[to].value(column).kind == kind || table.rows[to].value(column).kind == Cell::Kind::Empty))
                    ++to;
                if (const auto format = formatOf(kind); !format.isEmpty())
                    add({{u"repeatCell"_s, QJsonObject{{u"range"_s, rangeOf(id, from + 1, to + 1, column, column + 1)}, {u"cell"_s, format},
                                                       {u"fields"_s, u"userEnteredFormat.numberFormat"_s}}}}, 250);
                from = to;
            }
            if (m_fresh || known == tabs.end())
                add({{u"updateDimensionProperties"_s,
                      QJsonObject{{u"range"_s, QJsonObject{{u"sheetId"_s, id}, {u"dimension"_s, u"COLUMNS"_s}, {u"startIndex"_s, column}, {u"endIndex"_s, column + 1}}},
                                  {u"properties"_s, QJsonObject{{u"pixelSize"_s, widthOf(table, column)}}}, {u"fields"_s, u"pixelSize"_s}}}}, 200);
        }
    }
    sendNext();
}

void SheetWriter::add(const QJsonObject &request, qsizetype size)
{
    m_batch << request;
    m_size += size;
}

bool SheetWriter::addRows()
{
    if (m_table >= m_job.tables.size())
        return false;
    const auto &table = m_job.tables[m_table];
    QJsonArray rows;
    const auto top = m_row;
    for (; m_row <= table.rows.size() && m_size < kBatchBytes; ++m_row) {
        QJsonArray values;
        if (m_row == 0) {
            for (const auto &header : table.headers)
                values << QJsonObject{{u"userEnteredValue"_s, QJsonObject{{u"stringValue"_s, header}}}};
        } else {
            for (const auto &cell : table.rows[m_row - 1]) {
                const auto value = valueOf(cell);
                values << (value.isEmpty() ? QJsonObject() : QJsonObject{{u"userEnteredValue"_s, value}});
                m_size += 48 + (cell.kind == Cell::Kind::Text ? cell.text.toUtf8().size() : 0);
            }
        }
        rows << QJsonObject{{u"values"_s, values}};
    }
    if (!rows.isEmpty())
        add({{u"updateCells"_s, QJsonObject{{u"start"_s, QJsonObject{{u"sheetId"_s, kFirstTab + int(m_table)}, {u"rowIndex"_s, top}, {u"columnIndex"_s, 0}}},
                                            {u"rows"_s, rows}, {u"fields"_s, u"userEnteredValue"_s}}}}, 150);
    if (m_row > table.rows.size()) {
        ++m_table;
        m_row = 0;
    }
    return true;
}

std::optional<QJsonArray> SheetWriter::nextBatch()
{
    if (m_closed)
        return {};
    while (m_size < kBatchBytes && addRows()) {
    }
    const bool last = m_table >= m_job.tables.size();
    // satu kiriman berhasil semua atau batal semua. kalau lebih, filenya ditandai dulu
    const auto title = last ? m_finalTitle : markOf() + m_finalTitle;
    if (title != m_shownTitle) {
        m_batch.prepend(renameFile(title));
        m_shownTitle = title;
    }
    m_closed = last;
    m_size = 0;
    return std::exchange(m_batch, {});
}

void SheetWriter::sendNext()
{
    const auto batch = nextBatch();
    if (!batch)
        return finish(m_job.file);
    call("POST", fileUrl(u":batchUpdate"_s), {{u"requests"_s, *batch}}, false, [this](const Result<QJsonObject> &answer) {
        if (answer.ok())
            return sendNext();
        // lembarnya bisa baru saja diubah orang, atau kiriman tadi sebenarnya sudah masuk
        const auto code = answer.error().code;
        if ((code == ErrorCode::GoogleRefused || code == ErrorCode::GoogleGone) && m_restarts++ == 0)
            return look();
        finish(answer.error());
    });
}

} // namespace ks
