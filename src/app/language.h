#pragma once

#include <QDate>
#include <QLocale>
#include <QObject>
#include <QTranslator>

namespace ks {

// Bahasa aplikasi. Teks sumbernya Indonesia; bahasa Inggris dipasang sebagai terjemahan.
class LanguageManager : public QObject
{
    Q_OBJECT
public:
    explicit LanguageManager(QObject *parent = nullptr);
    ~LanguageManager() override;

    static LanguageManager *instance(); // kosong kalau belum dibuat
    void set(const QString &code); // "id" atau "en", langsung berlaku di semua layar yang terbuka
    QString code() const;

    // Pilihan tersimpan, atau menurut bahasa Windows kalau belum pernah dipilih.
    static QString initial(const QString &saved, const QLocale &system);

private:
    // Menu klik kanan di isian berasal dari Qt, yang tidak punya terjemahan Indonesia.
    class QtTexts : public QTranslator
    {
    public:
        bool isEmpty() const override { return false; }
        QString translate(const char *context, const char *source, const char *comment, int n) const override;
    };

    QTranslator m_english;
    QtTexts m_indonesian;
};

QString uiLanguage();                   // "id" atau "en"
QString uiDate(const QDate &date);      // "23 Desember 2026"
QString uiShortDate(const QDate &date); // "23/12/2026"
QString uiTime(const QDateTime &time);  // "14.07" atau "14:07"
QString uiDayMonth(const QDate &date, const QDate &today); // "23 Des", atau "23 Des 2025" kalau tahunnya lain
QString uiDaysAgo(const QDate &date, const QDate &today);  // "hari ini", "kemarin", "3 hari lalu", lalu tanggalnya

} // namespace ks
