#include <QDir>
#include <QProcess>
#include <QRegularExpression>
#include <QTemporaryDir>
#include <QTest>
#include <QXmlStreamReader>

using namespace Qt::StringLiterals;

namespace {

struct Message
{
    QString context;
    QString source;
    QString comment;
    QStringList translations;
    bool unfinished = false;

    QString key() const { return context + u" | "_s + source + (comment.isEmpty() ? QString() : u" | "_s + comment); }
};

QList<Message> read(const QString &path)
{
    QFile file(path);
    if (!file.open(QIODevice::ReadOnly))
        qFatal("%s tidak bisa dibaca", qPrintable(path));
    QList<Message> list;
    QXmlStreamReader xml(&file);
    QString context;
    while (!xml.atEnd()) {
        if (!xml.readNextStartElement() && !xml.isEndElement())
            continue;
        if (!xml.isStartElement())
            continue;
        if (xml.name() == "name"_L1) {
            context = xml.readElementText();
        } else if (xml.name() == "message"_L1) {
            Message m;
            m.context = context;
            while (xml.readNextStartElement()) {
                if (xml.name() == "source"_L1) {
                    m.source = xml.readElementText();
                } else if (xml.name() == "comment"_L1) {
                    m.comment = xml.readElementText();
                } else if (xml.name() == "translation"_L1) {
                    m.unfinished = xml.attributes().value("type"_L1) == "unfinished"_L1;
                    QString plain;
                    while (!(xml.readNext() == QXmlStreamReader::EndElement && xml.name() == "translation"_L1)) {
                        if (xml.isStartElement() && xml.name() == "numerusform"_L1)
                            m.translations << xml.readElementText();
                        else if (xml.isCharacters() && !xml.isWhitespace())
                            plain += xml.text();
                    }
                    if (!plain.isEmpty())
                        m.translations << plain;
                } else {
                    xml.skipCurrentElement();
                }
            }
            list << m;
        }
    }
    return list;
}

const auto kFile = QStringLiteral(KS_SOURCE_DIR "/i18n/kasirstok_en.ts");

QStringList markers(const QString &text)
{
    QStringList list;
    static const QRegularExpression marker(u"%([0-9]|n)"_s);
    for (const auto &match : marker.globalMatch(text))
        list << match.captured();
    list.sort();
    return list;
}

} // namespace

class TstI18n : public QObject
{
    Q_OBJECT
private slots:
    void semuaTeksDiterjemahkan()
    {
        QStringList missing;
        QSet<QString> known;
        for (const auto &m : read(kFile)) {
            known << m.key();
            if (m.unfinished || m.translations.isEmpty() || m.translations.contains(QString()))
                missing << m.key();
        }
        QVERIFY(known.size() > 400);
        QVERIFY2(missing.isEmpty(), qPrintable(missing.join(u'\n')));

        // Baca ulang kodenya: tidak ada teks baru yang belum masuk, dan tidak ada yang sudah tidak dipakai.
        QTemporaryDir dir;
        const auto copy = dir.filePath(u"baru.ts"_s);
        const auto root = QStringLiteral(KS_SOURCE_DIR);
        QProcess lupdate;
        lupdate.setWorkingDirectory(root);
        lupdate.start(QStringLiteral(KS_LUPDATE), {u"-silent"_s, u"-no-obsolete"_s, u"-locations"_s, u"none"_s, u"-source-language"_s, u"id_ID"_s,
                                                   u"-target-language"_s, u"en_US"_s, u"-I"_s, u"src"_s, u"src/app"_s, u"src/core"_s, u"-ts"_s, copy});
        QVERIFY(lupdate.waitForFinished(60'000));
        QCOMPARE(lupdate.exitCode(), 0);
        QSet<QString> used;
        for (const auto &m : read(copy))
            used << m.key();
        QVERIFY2((used - known).isEmpty(), qPrintable(QStringList((used - known).values()).join(u'\n')));
        QVERIFY2((known - used).isEmpty(), qPrintable(QStringList((known - used).values()).join(u'\n')));
    }

    void jumlahPenandaSama()
    {
        for (const auto &m : read(kFile)) {
            for (const auto &translation : m.translations)
                QVERIFY2(markers(translation) == markers(m.source), qPrintable(m.source + u" => "_s + translation));
        }
    }

    void tandaBacaAkhirSama()
    {
        const auto last = [](const QString &text) { return text.isEmpty() || !u".?!:"_s.contains(text.back()) ? QChar(u' ') : text.back(); };
        for (const auto &m : read(kFile)) {
            for (const auto &translation : m.translations)
                QVERIFY2(last(translation) == last(m.source), qPrintable(m.source + u" => "_s + translation));
        }
    }

    void istilahTetap()
    {
        // Istilah yang sama selalu diterjemahkan sama, supaya orang tidak mencari menu yang berganti nama.
        const QHash<QString, QString> terms{{u"Struk"_s, u"Receipt"_s},       {u"Riwayat"_s, u"History"_s}, {u"Stok"_s, u"Stock"_s},
                                            {u"Kembalian"_s, u"Change"_s},    {u"Kembali"_s, u"Back"_s},     {u"Uang pas"_s, u"Exact cash"_s},
                                            {u"Tahan"_s, u"Hold"_s},          {u"Pemilik"_s, u"Owner"_s},    {u"Cadangan"_s, u"Backup"_s},
                                            {u"Batalkan transaksi"_s, u"Void sale"_s}};
        int found = 0;
        for (const auto &m : read(kFile)) {
            if (!terms.contains(m.source))
                continue;
            ++found;
            QCOMPARE(m.translations.value(0), terms.value(m.source));
        }
        QVERIFY(found >= terms.size());
    }
};

QTEST_GUILESS_MAIN(TstI18n)
#include "tst_i18n.moc"
