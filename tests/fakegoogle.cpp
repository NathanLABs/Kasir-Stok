#include "fakegoogle.h"

#include <QCryptographicHash>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkProxy>
#include <QNetworkReply>
#include <QRegularExpression>
#include <QTcpSocket>
#include <QTimer>

using namespace ks;
using namespace Qt::StringLiterals;

namespace {

std::pair<int, QJsonObject> refused(int status, const QString &name, const QString &message)
{
    return {status, {{u"error"_s, QJsonObject{{u"code"_s, status}, {u"message"_s, message}, {u"status"_s, name}}}}};
}

std::pair<int, QJsonObject> invalid(const QString &message)
{
    return refused(400, u"INVALID_ARGUMENT"_s, message);
}

FakeGoogle::Sheet *byId(FakeGoogle::File &file, int id)
{
    for (auto &sheet : file.sheets) {
        if (sheet.id == id)
            return &sheet;
    }
    return nullptr;
}

QJsonObject propertiesOf(const FakeGoogle::Sheet &sheet, int index)
{
    return {{u"sheetId"_s, sheet.id},
            {u"title"_s, sheet.title},
            {u"index"_s, index},
            {u"gridProperties"_s, QJsonObject{{u"rowCount"_s, sheet.rows}, {u"columnCount"_s, sheet.columns}, {u"frozenRowCount"_s, sheet.frozen}}}};
}

// nama lembar tidak membedakan huruf besar
bool titleTaken(const FakeGoogle::File &file, const QString &title, int except)
{
    return std::ranges::any_of(file.sheets, [&](const auto &s) { return s.id != except && s.title.compare(title, Qt::CaseInsensitive) == 0; });
}

QString addSheet(FakeGoogle::File &file, const QJsonObject &p)
{
    FakeGoogle::Sheet sheet;
    sheet.id = p["sheetId"_L1].toInt(int(file.sheets.size()) + 5000);
    sheet.title = p["title"_L1].toString(u"Sheet%1"_s.arg(file.sheets.size() + 1));
    const auto grid = p["gridProperties"_L1].toObject();
    sheet.rows = grid["rowCount"_L1].toInt(1000);
    sheet.columns = grid["columnCount"_L1].toInt(26);
    sheet.frozen = grid["frozenRowCount"_L1].toInt();
    if (byId(file, sheet.id))
        return u"A sheet with the ID %1 already exists."_s.arg(sheet.id);
    if (titleTaken(file, sheet.title, -1))
        return u"A sheet with the name \"%1\" already exists. Please enter another name."_s.arg(sheet.title);
    if (sheet.frozen >= sheet.rows)
        return u"You can't freeze all visible rows"_s;
    file.sheets.insert(qBound(0, p["index"_L1].toInt(int(file.sheets.size())), int(file.sheets.size())), sheet);
    return {};
}

void merge(QJsonObject &cell, const QJsonObject &given, const QStringList &fields)
{
    for (const auto &field : fields) {
        const auto parts = field.split(u'.');
        if (parts.size() == 1) {
            if (given.contains(field))
                cell[field] = given[field];
            else
                cell.remove(field);
            continue;
        }
        auto inner = cell[parts[0]].toObject();
        const auto from = given[parts[0]].toObject();
        if (from.contains(parts[1]))
            inner[parts[1]] = from[parts[1]];
        else
            inner.remove(parts[1]);
        cell[parts[0]] = inner;
    }
}

} // namespace

QJsonValue FakeGoogle::Sheet::value(int row, int column) const
{
    const auto v = cells.value({row, column})["userEnteredValue"_L1].toObject();
    return v.contains("numberValue"_L1) ? v["numberValue"_L1] : v["stringValue"_L1];
}

QString FakeGoogle::Sheet::pattern(int row, int column) const
{
    const auto format = cells.value({row, column})["userEnteredFormat"_L1]["numberFormat"_L1];
    return format["type"_L1].toString() + u' ' + format["pattern"_L1].toString();
}

int FakeGoogle::Sheet::lastRow() const
{
    int last = -1;
    for (auto it = cells.begin(); it != cells.end(); ++it) {
        if (it.value().contains("userEnteredValue"_L1))
            last = qMax(last, it.key().first);
    }
    return last;
}

const FakeGoogle::Sheet *FakeGoogle::File::sheet(const QString &name) const
{
    for (const auto &sheet : sheets) {
        if (sheet.title == name)
            return &sheet;
    }
    return nullptr;
}

QJsonObject FakeGoogle::Request::json() const
{
    return QJsonDocument::fromJson(body).object();
}

QUrlQuery FakeGoogle::Request::form() const
{
    return QUrlQuery(QString::fromLatin1(body).replace(u'+', u"%20"_s));
}

FakeGoogle::FakeGoogle()
{
    connect(&m_server, &QTcpServer::newConnection, this, &FakeGoogle::welcome);
    m_browser.setProxy(QNetworkProxy::NoProxy);
    m_browser.setTransferTimeout(3000);
    turnOn();
}

FakeGoogle::~FakeGoogle() = default;

void FakeGoogle::turnOn()
{
    if (!m_server.listen(QHostAddress::LocalHost, m_port))
        qFatal("Google tiruan tidak bisa menyala: %s", qPrintable(m_server.errorString()));
    m_port = m_server.serverPort();
}

GoogleConfig FakeGoogle::config() const
{
    const auto root = u"http://127.0.0.1:%1"_s.arg(m_port);
    GoogleConfig config;
    config.clientId = u"kasir-stok.apps.example"_s;
    config.clientSecret = secretNeeded ? u"RAHASIA-APLIKASI"_s : QString();
    config.authorize = QUrl(root + u"/auth"_s);
    config.token = QUrl(root + u"/token"_s);
    config.revoke = QUrl(root + u"/revoke"_s);
    config.sheets = QUrl(root + u"/v4/spreadsheets"_s);
    config.drive = QUrl(root + u"/drive/v3"_s);
    config.systemProxy = false;
    return config;
}

QString FakeGoogle::signedInAs(const QString &email)
{
    const auto token = u"1//RAHASIA-refresh-%1"_s.arg(m_next++);
    m_refresh[token] = email;
    return token;
}

int FakeGoogle::count(const QString &path) const
{
    return int(std::ranges::count_if(requests, [&](const Request &r) { return r.path.contains(path); }));
}

FakeGoogle::File *FakeGoogle::only()
{
    if (files.size() != 1)
        qFatal("Ada %d file, bukan satu", int(files.size()));
    return &files.first();
}

bool FakeGoogle::browse(const QUrl &address)
{
    opened << address;
    if (address.path() != "/auth"_L1 || consent == Consent::Nothing)
        return true;
    const QUrlQuery query(address);
    const auto value = [&](const QString &name) { return query.queryItemValue(name, QUrl::FullyDecoded); };
    QUrlQuery back;
    if (consent == Consent::Deny) {
        back.addQueryItem(u"error"_s, u"access_denied"_s);
    } else {
        const auto code = u"4/0RAHASIA-kode-%1"_s.arg(m_next++);
        m_codes[code] = {value(u"code_challenge"_s), value(u"redirect_uri"_s), account,
                         consent == Consent::Allow ? value(u"scope"_s) : u"openid"_s};
        back.addQueryItem(u"code"_s, QString::fromLatin1(QUrl::toPercentEncoding(code)));
        back.addQueryItem(u"scope"_s, value(u"scope"_s));
    }
    back.addQueryItem(u"state"_s, value(u"state"_s));
    QUrl url(value(u"redirect_uri"_s) + u'/');
    url.setQuery(back);
    auto *reply = m_browser.get(QNetworkRequest(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply] {
        lastPage = reply->readAll();
        reply->deleteLater();
    });
    return true;
}

void FakeGoogle::welcome()
{
    while (auto *socket = m_server.nextPendingConnection()) {
        socket->setParent(this);
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
        if (m_offline) {
            socket->abort();
            continue;
        }
        connect(socket, &QTcpSocket::readyRead, this, [this, socket] { read(socket); });
    }
}

void FakeGoogle::read(QTcpSocket *socket)
{
    const auto raw = socket->peek(socket->bytesAvailable());
    const auto end = raw.indexOf("\r\n\r\n");
    if (end < 0)
        return;
    Request request;
    const auto lines = raw.first(end).split('\n');
    const auto first = lines[0].trimmed().split(' ');
    for (const auto &line : lines.sliced(1))
        request.headers[line.left(line.indexOf(':')).trimmed().toLower()] = line.mid(line.indexOf(':') + 1).trimmed();
    const auto length = request.headers.value("content-length").toLongLong();
    if (raw.size() < end + 4 + length)
        return;
    socket->disconnect(this);
    socket->readAll();
    request.verb = first[0];
    const auto url = QUrl(u"http://x"_s + QString::fromLatin1(first[1]));
    request.path = url.path();
    request.query = QUrlQuery(url);
    request.body = raw.sliced(end + 4, length);
    biggestBody = qMax(biggestBody, request.body.size());
    requests << request;
    // untuk dibandingkan dengan definisi resmi Google
    if (const auto folder = qEnvironmentVariable("KS_GOOGLE_LOG"); !folder.isEmpty() && request.path.startsWith("/v4/"_L1)) {
        static int number = 0;
        QFile file(u"%1/%2-%3.json"_s.arg(folder, QString::number(QCoreApplication::applicationPid())).arg(number++, 5, 10, u'0'));
        if (file.open(QIODevice::WriteOnly))
            file.write(request.verb + ' ' + first[1] + '\n' + request.body);
    }
    QTimer::singleShot(delayMs, socket, [this, socket, request] { answer(socket, request); });
}

void FakeGoogle::answer(QTcpSocket *socket, const Request &request)
{
    int status = 0;
    QByteArray body;
    bool troubled = false;
    for (auto &trouble : troubles) {
        if (trouble.times <= 0 || !request.path.contains(trouble.path))
            continue;
        if (trouble.skip > 0) {
            --trouble.skip;
            continue;
        }
        --trouble.times;
        if (trouble.applied)
            reply(request);
        troubled = true;
        status = trouble.status;
        body = trouble.body;
        break;
    }
    if (troubled && status == 0)
        return socket->abort();
    if (!troubled) {
        const auto [code, json] = reply(request);
        status = code;
        body = QJsonDocument(json).toJson();
    }
    socket->write("HTTP/1.1 " + QByteArray::number(status) + " X\r\nContent-Type: application/json; charset=UTF-8\r\nContent-Length: "
                  + QByteArray::number(body.size()) + "\r\nConnection: close\r\n\r\n" + body);
    socket->disconnectFromHost();
}

std::pair<int, QJsonObject> FakeGoogle::reply(const Request &request)
{
    if (request.path == "/token"_L1)
        return token(request.form());
    if (request.path == "/revoke"_L1) {
        const auto given = request.form().queryItemValue(u"token"_s, QUrl::FullyDecoded);
        return m_refresh.remove(given) ? std::pair(200, QJsonObject()) : std::pair(400, QJsonObject{{u"error"_s, u"invalid_token"_s}});
    }
    const auto who = m_access.value(QString::fromLatin1(request.headers.value("authorization")).section(u' ', 1));
    if (who.isEmpty())
        return refused(401, u"UNAUTHENTICATED"_s, u"Request had invalid authentication credentials."_s);
    if (request.path.startsWith("/drive/v3/"_L1)) {
        if (driveOff)
            return refused(403, u"PERMISSION_DENIED"_s, u"Google Drive API has not been used in project 1 before or it is disabled."_s);
        if (request.path == "/drive/v3/about"_L1)
            return {200, {{u"user"_s, QJsonObject{{u"emailAddress"_s, who}}}}};
        if (request.path == "/drive/v3/files"_L1)
            return {200, {{u"files"_s, search(request.query.queryItemValue(u"q"_s, QUrl::FullyDecoded), who)}}};
        const auto it = files.constFind(request.path.section(u'/', -1));
        if (it == files.constEnd() || it->owner != who)
            return refused(404, u"NOT_FOUND"_s, u"File not found"_s);
        return {200, {{u"trashed"_s, it->trashed}}};
    }
    if (request.path.startsWith("/v4/spreadsheets"_L1))
        return spreadsheets(request, who);
    return refused(404, u"NOT_FOUND"_s, u"?"_s);
}

std::pair<int, QJsonObject> FakeGoogle::token(const QUrlQuery &form)
{
    const auto value = [&](const QString &name) { return form.queryItemValue(name, QUrl::FullyDecoded); };
    const auto no = [](const QString &why) { return std::pair(400, QJsonObject{{u"error"_s, why}}); };
    if (value(u"client_id"_s) != config().clientId)
        return no(u"invalid_client"_s);
    if (secretNeeded && value(u"client_secret"_s) != config().clientSecret)
        return no(u"invalid_request"_s);
    QString who, scope = QString::fromLatin1(kGoogleScope);
    QJsonObject json{{u"expires_in"_s, 3599}, {u"token_type"_s, u"Bearer"_s}};
    if (value(u"grant_type"_s) == "authorization_code"_L1) {
        const auto code = m_codes.take(value(u"code"_s));
        const auto challenge = QCryptographicHash::hash(value(u"code_verifier"_s).toLatin1(), QCryptographicHash::Sha256)
                                   .toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals);
        if (code.account.isEmpty() || code.challenge != QString::fromLatin1(challenge) || code.redirect != value(u"redirect_uri"_s))
            return no(u"invalid_grant"_s);
        who = code.account;
        scope = code.scope;
        json[u"refresh_token"_s] = signedInAs(who);
    } else {
        who = m_refresh.value(value(u"refresh_token"_s));
        if (who.isEmpty())
            return no(u"invalid_grant"_s);
        if (rotateRefresh) {
            m_refresh.remove(value(u"refresh_token"_s));
            json[u"refresh_token"_s] = signedInAs(who);
        }
    }
    const auto access = u"ya29.RAHASIA-akses-%1"_s.arg(m_next++);
    m_access[access] = who;
    json[u"access_token"_s] = access;
    json[u"scope"_s] = scope;
    return {200, json};
}

std::pair<int, QJsonObject> FakeGoogle::spreadsheets(const Request &request, const QString &who)
{
    const auto rest = request.path.section(u'/', 3);
    const auto json = request.json();
    if (rest.isEmpty() && request.verb == "POST") {
        File file;
        file.owner = who;
        file.title = json["properties"_L1]["title"_L1].toString();
        file.locale = json["properties"_L1]["locale"_L1].toString();
        file.created = time();
        if (localeRefused && !file.locale.isEmpty())
            return invalid(u"Invalid value at 'spreadsheet.properties.locale'"_s);
        for (const auto &sheet : json["sheets"_L1].toArray()) {
            if (const auto wrong = addSheet(file, sheet["properties"_L1].toObject()); !wrong.isEmpty())
                return invalid(wrong);
        }
        const auto id = u"1Fake_file-%1"_s.arg(m_next++);
        files[id] = file;
        return {200, {{u"spreadsheetId"_s, id}, {u"spreadsheetUrl"_s, u"https://docs.google.com/spreadsheets/d/"_s + id}}};
    }
    const auto id = rest.section(u':', 0, 0);
    const auto it = files.find(id);
    if (it == files.end())
        return refused(404, u"NOT_FOUND"_s, u"Requested entity was not found."_s);
    if (it->owner != who)
        return refused(403, u"PERMISSION_DENIED"_s, u"The caller does not have permission"_s);
    if (request.verb == "GET") {
        QJsonArray sheets;
        for (int i = 0; i < it->sheets.size(); ++i)
            sheets << QJsonObject{{u"properties"_s, propertiesOf(it->sheets[i], i)}};
        return {200, {{u"properties"_s, QJsonObject{{u"title"_s, it->title}}}, {u"sheets"_s, sheets}}};
    }
    if (!rest.endsWith(":batchUpdate"_L1))
        return refused(404, u"NOT_FOUND"_s, u"?"_s);
    if (it->locked)
        return refused(403, u"PERMISSION_DENIED"_s, u"The caller does not have permission"_s);
    auto changed = *it;
    int number = 0;
    for (const auto &one : json["requests"_L1].toArray()) {
        if (const auto wrong = apply(changed, one.toObject()); !wrong.isEmpty())
            return invalid(u"Invalid requests[%1]: %2"_s.arg(number).arg(wrong));
        ++number;
    }
    if (number == 0)
        return invalid(u"Must specify at least one request."_s);
    *it = changed;
    return {200, {{u"spreadsheetId"_s, id}}};
}

// hanya bentuk pencarian yang dipakai Kasir Stok
QJsonArray FakeGoogle::search(const QString &query, const QString &who) const
{
    static const QRegularExpression form(uR"(^name = '((?:[^'\\]|\\.)*)' and createdTime > '([^']+)' and trashed = false$)"_s);
    const auto m = form.match(query);
    if (!m.hasMatch())
        qFatal("Pencarian yang tidak dikenal: %s", qPrintable(query));
    auto name = m.captured(1);
    name.replace(u"\\'"_s, u"'"_s).replace(u"\\\\"_s, u"\\"_s);
    const auto since = QDateTime::fromString(m.captured(2), Qt::ISODate);
    if (!since.isValid())
        qFatal("Waktu pencarian tidak dikenal: %s", qPrintable(m.captured(2)));
    QJsonArray found;
    for (auto it = files.begin(); it != files.end(); ++it) {
        if (it->owner == who && !it->trashed && it->title == name && it->created > since)
            found << QJsonObject{{u"id"_s, it.key()}};
    }
    return found;
}

QString FakeGoogle::apply(File &file, const QJsonObject &request)
{
    if (request.size() != 1)
        return u"harus satu jenis"_s;
    const auto name = request.keys().first();
    const auto r = request[name].toObject();
    const auto fields = r["fields"_L1].toString().split(u',', Qt::SkipEmptyParts);
    if (name == "updateSpreadsheetProperties"_L1) {
        file.title = r["properties"_L1]["title"_L1].toString();
        return fields == QStringList{u"title"_s} ? QString() : u"fields"_s;
    }
    if (name == "addSheet"_L1)
        return addSheet(file, r["properties"_L1].toObject());

    auto area = r["range"_L1].toObject();
    if (name == "updateSheetProperties"_L1)
        area = r["properties"_L1].toObject();
    else if (name == "appendDimension"_L1)
        area = r;
    else if (r.contains("start"_L1))
        area = r["start"_L1].toObject();
    auto *sheet = byId(file, area["sheetId"_L1].toInt(-1));
    if (!sheet)
        return u"No grid with id: %1"_s.arg(area["sheetId"_L1].toInt(-1));

    if (name == "updateSheetProperties"_L1) {
        for (const auto &field : fields) {
            if (field == "title"_L1) {
                const auto title = r["properties"_L1]["title"_L1].toString();
                if (titleTaken(file, title, sheet->id))
                    return u"A sheet with the name \"%1\" already exists."_s.arg(title);
                sheet->title = title;
            } else if (field == "gridProperties.frozenRowCount"_L1) {
                sheet->frozen = r["properties"_L1]["gridProperties"_L1]["frozenRowCount"_L1].toInt();
            } else {
                return field;
            }
        }
        return {};
    }
    if (name == "appendDimension"_L1) {
        const int more = r["length"_L1].toInt();
        if (more <= 0)
            return u"length"_s;
        (r["dimension"_L1].toString() == "ROWS"_L1 ? sheet->rows : sheet->columns) += more;
        return {};
    }
    if (name == "updateDimensionProperties"_L1) {
        for (int c = area["startIndex"_L1].toInt(); c < area["endIndex"_L1].toInt(); ++c)
            sheet->widths[c] = r["properties"_L1]["pixelSize"_L1].toInt();
        return fields == QStringList{u"pixelSize"_s} ? QString() : u"fields"_s;
    }

    const auto rows = r["rows"_L1].toArray();
    if (name == "updateCells"_L1 && r.contains("start"_L1)) {
        const int top = area["rowIndex"_L1].toInt(), left = area["columnIndex"_L1].toInt();
        if (top + rows.size() > sheet->rows)
            return u"Attempting to write row: %1, beyond the last requested row of: %2"_s.arg(top + rows.size() - 1).arg(sheet->rows - 1);
        for (int y = 0; y < rows.size(); ++y) {
            const auto values = rows[y]["values"_L1].toArray();
            if (left + values.size() > sheet->columns)
                return u"Attempting to write column: %1"_s.arg(left + values.size() - 1);
            for (int x = 0; x < values.size(); ++x) {
                if (values[x]["userEnteredValue"_L1]["stringValue"_L1].toString().size() > 50'000)
                    return u"Your input contains more than the maximum of 50000 characters in a single cell."_s;
                merge(sheet->cells[{top + y, left + x}], values[x].toObject(), fields);
            }
        }
        return {};
    }
    const int top = area["startRowIndex"_L1].toInt(), bottom = area["endRowIndex"_L1].toInt(sheet->rows);
    const int left = area["startColumnIndex"_L1].toInt(), right = area["endColumnIndex"_L1].toInt(sheet->columns);
    if (bottom > sheet->rows || right > sheet->columns || top >= bottom || left >= right)
        return u"range exceeds grid limits: %1-%2, %3-%4"_s.arg(top).arg(bottom).arg(left).arg(right);
    if (name == "updateCells"_L1 && rows.isEmpty()) {
        for (auto it = sheet->cells.begin(); it != sheet->cells.end(); ++it) {
            const auto [y, x] = it.key();
            if (y >= top && y < bottom && x >= left && x < right)
                merge(*it, {}, fields);
        }
        return {};
    }
    if (name == "repeatCell"_L1) {
        for (int y = top; y < bottom; ++y) {
            for (int x = left; x < right; ++x)
                merge(sheet->cells[{y, x}], r["cell"_L1].toObject(), fields);
        }
        return {};
    }
    return u"Unknown name \"%1\""_s.arg(name);
}
