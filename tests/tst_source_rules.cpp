// Menjaga aturan proyek yang tidak bisa dijaga compiler.
#include <QDirIterator>
#include <QFile>
#include <QRegularExpression>
#include <QTest>

using namespace Qt::StringLiterals;

namespace {

struct Source
{
    QString name;
    QString text; // tanpa komentar
};

QString withoutComments(QString text)
{
    static const QRegularExpression block(u"/\\*.*?\\*/"_s, QRegularExpression::DotMatchesEverythingOption);
    static const QRegularExpression line(u"(?<![:\"])//[^\\n]*"_s);
    return text.remove(block).remove(line);
}

QList<Source> sources(const QString &folder, const QStringList &patterns)
{
    QList<Source> list;
    QDirIterator it(QStringLiteral(KS_SOURCE_DIR) + folder, patterns, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        QFile f(it.next());
        if (f.open(QIODevice::ReadOnly))
            list << Source{it.fileName(), withoutComments(QString::fromUtf8(f.readAll()))};
    }
    return list;
}

} // namespace

class TstSourceRules : public QObject
{
    Q_OBJECT
private slots:
    void inti_tanpaPecahan()
    {
        const auto files = sources(u"/src/core"_s, {u"*.h"_s, u"*.cpp"_s});
        QVERIFY(files.size() >= 10);
        static const QRegularExpression rx(u"\\b(float|double|qreal|toDouble|toFloat|qRound|REAL)\\b"_s);
        for (const auto &f : files) {
            const auto m = rx.match(f.text);
            QVERIFY2(!m.hasMatch(), qPrintable(f.name + u": "_s + m.captured()));
        }
    }

    void layar_tanpaSql()
    {
        static const QRegularExpression rx(u"QSql|\\bQuery\\s|core/database\\.h"_s);
        for (const auto &f : sources(u"/src/app"_s, {u"*.h"_s, u"*.cpp"_s})) {
            if (f.name.startsWith(u"appcontext"_s))
                continue; // satu-satunya tempat yang membuka database
            const auto m = rx.match(f.text);
            QVERIFY2(!m.hasMatch(), qPrintable(f.name + u": "_s + m.captured()));
        }
    }

    // Nilai selalu lewat parameter. SQL tidak pernah dirangkai dari teks lain.
    void sql_tidakDirangkai()
    {
        static const QRegularExpression statement(u"\\bQuery\\b[^;]*;"_s);
        static const QRegularExpression verb(u"\\b(SELECT|INSERT|UPDATE|DELETE|REPLACE)\\b"_s);
        static const QRegularExpression glued(u"\\.arg\\(|\"_s\\s*\\+|\\+\\s*u?\"|%\\s*u?\"|asprintf|QStringBuilder"_s);
        int checked = 0;
        for (const auto &f : sources(u"/src/core"_s, {u"*.cpp"_s})) {
            auto it = statement.globalMatch(f.text);
            while (it.hasNext()) {
                const auto text = it.next().captured();
                if (!verb.match(text).hasMatch())
                    continue;
                ++checked;
                QVERIFY2(!glued.match(text).hasMatch(), qPrintable(f.name + u": "_s + text.left(200)));
            }
            QVERIFY2(!f.text.contains(u"QSqlQuery"_s) || f.name == u"database.cpp"_s, qPrintable(f.name));
        }
        QVERIFY(checked > 0);
    }

    void modulQt_hanyaYangDiizinkan()
    {
        static const QStringList allowed{u"Core"_s, u"Gui"_s, u"Widgets"_s, u"Sql"_s, u"PrintSupport"_s,
                                         u"Svg"_s,  u"Test"_s, u"LinguistTools"_s, u"qmake"_s};
        static const QRegularExpression link(u"Qt6::(\\w+)"_s);
        static const QRegularExpression find(u"find_package\\(Qt6[^)]*COMPONENTS([^)]*)\\)"_s);
        auto files = sources(u"/src"_s, {u"CMakeLists.txt"_s}) + sources(u"/tests"_s, {u"CMakeLists.txt"_s});
        QFile root(QStringLiteral(KS_SOURCE_DIR) + u"/CMakeLists.txt"_s);
        QVERIFY(root.open(QIODevice::ReadOnly));
        files << Source{u"CMakeLists.txt"_s, QString::fromUtf8(root.readAll())};
        for (const auto &f : files) {
            QStringList used;
            for (auto it = link.globalMatch(f.text); it.hasNext();)
                used << it.next().captured(1);
            for (auto it = find.globalMatch(f.text); it.hasNext();)
                used << it.next().captured(1).split(QRegularExpression(u"\\s+"_s), Qt::SkipEmptyParts);
            for (const auto &module : used)
                QVERIFY2(allowed.contains(module), qPrintable(f.name + u": "_s + module));
        }
    }

    // Roda mouse di atas QComboBox biasa mengganti pilihannya diam-diam.
    void daftarPilihan_tidakBerubahKarenaRoda()
    {
        for (const auto &f : sources(u"/src/app"_s, {u"*.h"_s, u"*.cpp"_s}))
            QVERIFY2(!f.text.contains(u"new QComboBox"_s), qPrintable(f.name));
    }

    // Versi 0.1 tidak membuka jaringan.
    void tanpaJaringan()
    {
        static const QRegularExpression rx(u"QNetwork|QTcp|QLocalServer|QLocalSocket|winhttp|wininet|winsock"_s,
                                           QRegularExpression::CaseInsensitiveOption);
        for (const auto &f : sources(u"/src"_s, {u"*.h"_s, u"*.cpp"_s})) {
            const auto m = rx.match(f.text);
            QVERIFY2(!m.hasMatch(), qPrintable(f.name + u": "_s + m.captured()));
        }
    }

    // Folder Preparation di komputer pembuat bisa berisi QRIS dan logonya sendiri.
    void installer_tidakMembawaFilePribadi()
    {
        const auto read = [](const QString &name) {
            QFile f(QStringLiteral(KS_SOURCE_DIR) + name);
            return f.open(QIODevice::ReadOnly) ? QString::fromUtf8(f.readAll()) : QString();
        };
        const auto script = read(u"/installer/KasirStok.iss"_s), ignored = read(u"/.gitignore"_s);
        QVERIFY(script.contains(u"Preparation\\BACA-DULU.txt"_s));
        QVERIFY(!script.contains(u"Preparation\\*"_s));
        QVERIFY(ignored.contains(u"\nPreparation/*\n!Preparation/BACA-DULU.txt\n"_s));
        QVERIFY2(!script.contains(u"[InstallDelete]"_s), "Folder pemasangannya bisa berisi file program lain");
    }

    // "Batal" sebagai tombol penutup tertukar dengan Batalkan transaksi.
    void tombolPenutup_bukanBatal()
    {
        static const QRegularExpression rx(u"tr\\(\"Batal\"\\)|StandardButton|QMessageBox"_s);
        for (const auto &f : sources(u"/src/app"_s, {u"*.cpp"_s})) {
            if (f.name.startsWith(u"history"_s))
                continue; // "Batal" di sini status transaksi
            const auto m = rx.match(f.text);
            QVERIFY2(!m.hasMatch(), qPrintable(f.name + u": "_s + m.captured()));
        }
    }
};

QTEST_APPLESS_MAIN(TstSourceRules)
#include "tst_source_rules.moc"
