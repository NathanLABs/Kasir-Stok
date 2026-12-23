#include "core/volumes.h"

#include <QDir>

#include <windows.h>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

const wchar_t *wide(const QString &text)
{
    return reinterpret_cast<const wchar_t *>(text.utf16());
}

QString serialOfRoot(const QString &root)
{
    const auto type = GetDriveTypeW(wide(root));
    if (type != DRIVE_FIXED && type != DRIVE_REMOVABLE)
        return {};
    DWORD serial = 0;
    if (!GetVolumeInformationW(wide(root), nullptr, 0, &serial, nullptr, nullptr, nullptr, 0))
        return {};
    const auto hex = QString::number(serial, 16).rightJustified(8, u'0').toUpper();
    return hex.first(4) + u'-' + hex.sliced(4);
}

// Pembaca kartu yang kosong tidak boleh memunculkan kotak pesan Windows.
class QuietErrors
{
public:
    QuietErrors() { SetThreadErrorMode(SEM_FAILCRITICALERRORS, &m_old); }
    ~QuietErrors() { SetThreadErrorMode(m_old, nullptr); }

private:
    DWORD m_old = 0;
};

} // namespace

QString Volumes::serialOf(const QString &path) const
{
    const QuietErrors quiet;
    wchar_t root[MAX_PATH + 1] = {};
    if (!GetVolumePathNameW(wide(QDir::toNativeSeparators(path)), root, MAX_PATH))
        return {};
    return serialOfRoot(QString::fromWCharArray(root));
}

QString Volumes::rootOf(const QString &serial) const
{
    if (serial.isEmpty())
        return {};
    const QuietErrors quiet;
    const DWORD drives = GetLogicalDrives();
    for (int i = 0; i < 26; ++i) {
        if (!(drives & (1u << i)))
            continue;
        const QString root = QChar(u'A' + i) + u":\\"_s;
        if (serialOfRoot(root) == serial)
            return QDir::fromNativeSeparators(root);
    }
    return {};
}

} // namespace ks
