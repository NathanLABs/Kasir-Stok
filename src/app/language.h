#pragma once

#include "core/money.h"

#include <QDate>
#include <QLocale>
#include <QObject>
#include <QTranslator>

namespace ks {

class LanguageManager : public QObject
{
    Q_OBJECT
public:
    explicit LanguageManager(QObject *parent = nullptr);
    ~LanguageManager() override;

    static LanguageManager *instance();
    void set(const QString &code);
    QString code() const;

    static QString initial(const QString &saved, const QLocale &system);

private:
    // menu klik kanan bawaan Qt tidak punya bahasa Indonesia
    class QtTexts : public QTranslator
    {
    public:
        bool isEmpty() const override { return false; }
        QString translate(const char *context, const char *source, const char *comment, int n) const override;
    };

    QTranslator m_english;
    QtTexts m_indonesian;
};

QString uiLanguage();
QString uiDate(const QDate &date);      // "23 Desember 2026"
QString uiFormat(const QDate &date, const QString &format);
QString uiRange(const QDate &from, const QDate &to); // "17 sampai 23 Desember 2026"
QString uiShortDate(const QDate &date); // "23/12/2026"
QString uiTime(const QDateTime &time);  // "14.07"
QString uiDayMonth(const QDate &date, const QDate &today); // "23 Des"
QString uiShortMoney(Rupiah amount); // "500 rb", "1,5 jt"
QString uiDaysAgo(const QDate &date, const QDate &today);  // "hari ini", "kemarin", "3 hari lalu"

} // namespace ks
