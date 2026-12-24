#include "app/singleinstance.h"

#include <QCryptographicHash>
#include <QDir>
#include <QWinEventNotifier>

#include <windows.h>

using namespace Qt::StringLiterals;

namespace ks {

SingleInstance::SingleInstance(const QString &dataDir, QObject *parent) : QObject(parent)
{
    const auto folder = QDir(dataDir).absolutePath().toLower().toUtf8();
    const auto id = QString::fromLatin1(QCryptographicHash::hash(folder, QCryptographicHash::Sha1).toHex());
    const auto wide = [](const QString &s) { return reinterpret_cast<const wchar_t *>(s.utf16()); };
    const QString eventName = u"Local\\KasirStok-buka-"_s + id;
    const QString mutexName = u"Local\\KasirStok-"_s + id;

    m_event = CreateEventW(nullptr, FALSE, FALSE, wide(eventName));
    m_mutex = CreateMutexW(nullptr, FALSE, wide(mutexName));
    m_first = GetLastError() != ERROR_ALREADY_EXISTS;
    if (m_first) {
        auto *notifier = new QWinEventNotifier(m_event, this);
        connect(notifier, &QWinEventNotifier::activated, this, &SingleInstance::activated);
    } else {
        AllowSetForegroundWindow(ASFW_ANY); // izinkan jendela pertama maju ke depan
        SetEvent(m_event);
    }
}

SingleInstance::~SingleInstance()
{
    release();
}

void SingleInstance::release()
{
    qDeleteAll(findChildren<QWinEventNotifier *>());
    for (auto *handle : {std::exchange(m_mutex, nullptr), std::exchange(m_event, nullptr)}) {
        if (handle)
            CloseHandle(handle);
    }
}

} // namespace ks
