#include "app/language.h"

#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace ks {

namespace {
QString g_code = u"id"_s;
LanguageManager *g_instance = nullptr;
}

LanguageManager::LanguageManager(QObject *parent) : QObject(parent)
{
    g_instance = this;
    if (!m_english.load(u":/i18n/kasirstok_en.qm"_s))
        qWarning("Terjemahan Inggris tidak ditemukan");
    if (g_code == "id"_L1)
        QCoreApplication::installTranslator(&m_indonesian);
}

QString LanguageManager::QtTexts::translate(const char *context, const char *source, const char *, int) const
{
    const QLatin1StringView where(context), text(source);
    if (where != "QLineEdit"_L1 && where != "QWidgetTextControl"_L1 && where != "QAbstractSpinBox"_L1)
        return {};
    static const std::pair<QLatin1StringView, QString> texts[] = {
        {"&Undo"_L1, u"&Urungkan"_s},   {"&Redo"_L1, u"U&langi"_s},          {"Cu&t"_L1, u"&Potong"_s},
        {"&Copy"_L1, u"&Salin"_s},      {"&Paste"_L1, u"&Tempel"_s},         {"Delete"_L1, u"Hapus"_s},
        {"Select All"_L1, u"Pilih semua"_s}, {"&Select All"_L1, u"Pilih &semua"_s}, {"Copy &Link Location"_L1, u"Salin tautan"_s},
        {"&Step up"_L1, u"&Naik"_s},    {"Step &down"_L1, u"&Turun"_s}};
    for (const auto &[english, indonesian] : texts) {
        if (text == english)
            return indonesian;
    }
    return {};
}

LanguageManager::~LanguageManager()
{
    set(u"id"_s);
    g_instance = nullptr;
}

LanguageManager *LanguageManager::instance()
{
    return g_instance;
}

QString LanguageManager::code() const
{
    return g_code;
}

void LanguageManager::set(const QString &code)
{
    const auto wanted = code == "en"_L1 ? u"en"_s : u"id"_s;
    if (wanted == g_code)
        return;
    g_code = wanted;
    const bool english = g_code == "en"_L1;
    QCoreApplication::removeTranslator(english ? static_cast<QTranslator *>(&m_indonesian) : &m_english);
    QCoreApplication::installTranslator(english ? &m_english : static_cast<QTranslator *>(&m_indonesian));
}

QString LanguageManager::initial(const QString &saved, const QLocale &system)
{
    if (saved == "id"_L1 || saved == "en"_L1)
        return saved;
    return system.language() == QLocale::English ? u"en"_s : u"id"_s;
}

QString uiLanguage()
{
    return g_code;
}

QString uiDate(const QDate &date)
{
    const QLocale locale = g_code == "en"_L1 ? QLocale(QLocale::English, QLocale::UnitedKingdom)
                                             : QLocale(QLocale::Indonesian, QLocale::Indonesia);
    return locale.toString(date, u"d MMMM yyyy"_s);
}

QString uiShortDate(const QDate &date)
{
    return date.toString(u"dd/MM/yyyy"_s);
}

QString uiTime(const QDateTime &time)
{
    return time.toLocalTime().toString(g_code == "en"_L1 ? u"HH:mm"_s : u"HH.mm"_s);
}

QString uiDayMonth(const QDate &date, const QDate &today)
{
    const QLocale locale(g_code == "en"_L1 ? QLocale::English : QLocale::Indonesian);
    return locale.toString(date, date.year() == today.year() ? u"d MMM"_s : u"d MMM yyyy"_s);
}

QString uiDaysAgo(const QDate &date, const QDate &today)
{
    const auto days = date.daysTo(today);
    if (days == 0)
        return LanguageManager::tr("hari ini");
    if (days == 1)
        return LanguageManager::tr("kemarin");
    if (days > 1 && days <= 30)
        return LanguageManager::tr("%n hari lalu", nullptr, int(days));
    return uiDayMonth(date, today);
}

} // namespace ks
