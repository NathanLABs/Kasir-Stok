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
    if (g_code == "en"_L1)
        QCoreApplication::installTranslator(&m_english);
    else
        QCoreApplication::removeTranslator(&m_english);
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

} // namespace ks
