#pragma once

#include "core/result.h"
#include "core/sheet.h"

#include <QDateTime>
#include <QJsonArray>
#include <QObject>

#include <functional>
#include <memory>

namespace ks {

class GoogleClient;
struct GoogleConfig;

struct SheetJob
{
    QString file; // kosong = buat file baru
    QString title;
    QList<SheetTable> tables;
    bool keepTitle = false; // file bulanan boleh diganti namanya oleh Pemilik
    QDateTime tried;        // pernah dicoba dibuat, tapi jawabannya tidak sampai
};

struct SheetSteps
{
    std::function<void()> creating;
    std::function<void(const QString &file)> created;
    std::function<void(const Result<QString> &file)> done;
};

// menulis tabel ke satu file Google Sheets, satu tabel satu lembar
class SheetWriter : public QObject
{
public:
    SheetWriter(const GoogleConfig &config, GoogleClient &client);
    ~SheetWriter() override;

    void start(const SheetJob &job, const SheetSteps &steps);
    void stop();

private:
    struct Tab
    {
        int id = 0;
        QString title;
        int rows = 0;
        int columns = 0;
    };
    static QJsonObject newTab(const Tab &tab, int index);

    void look();
    void makeFile();
    void search();
    void create(bool withLocale);
    void inspect();
    void prepare(const QList<Tab> &tabs, const QString &title);
    void sendNext();
    void finish(const Result<QString> &result);

    // permintaan disusun sedikit demi sedikit supaya laporan bertahun-tahun tidak memenuhi memori
    std::optional<QJsonArray> nextBatch();
    void add(const QJsonObject &request, qsizetype size);
    bool addRows();

    QUrl fileUrl(const QString &more) const;
    template <class Then>
    void call(const QByteArray &verb, const QUrl &url, const QJsonObject &body, bool once, Then then);

    const GoogleConfig &m_config;
    GoogleClient &m_client;
    SheetJob m_job;
    SheetSteps m_steps;
    std::unique_ptr<QObject> m_run; // dihapus = semua permintaannya berhenti
    int m_restarts = 0;
    bool m_fresh = false; // file baru, lebar kolomnya belum diatur orang

    QString m_finalTitle, m_shownTitle;
    QJsonArray m_batch;
    qsizetype m_size = 0;
    qsizetype m_table = 0, m_row = 0;
    QList<qsizetype> m_gridRows; // tinggi lembar yang sudah ada, 0 = lembar baru
    bool m_closed = false;
};

} // namespace ks
