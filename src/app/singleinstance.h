#pragma once

#include <QObject>

class QWinEventNotifier;

namespace ks {

// Satu aplikasi untuk satu folder data. Aplikasi kedua membangunkan yang pertama lalu menutup diri.
class SingleInstance : public QObject
{
    Q_OBJECT
public:
    explicit SingleInstance(const QString &dataDir, QObject *parent = nullptr);
    ~SingleInstance() override;

    bool isFirst() const { return m_first; }
    void release(); // aplikasi berikutnya boleh berjalan

signals:
    void activated(); // ada yang mencoba membuka aplikasi lagi

private:
    void *m_mutex = nullptr;
    void *m_event = nullptr;
    bool m_first = false;
};

} // namespace ks
