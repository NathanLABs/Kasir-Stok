#pragma once

#include <QObject>

class QWinEventNotifier;

namespace ks {

// satu aplikasi per folder data
class SingleInstance : public QObject
{
    Q_OBJECT
public:
    explicit SingleInstance(const QString &dataDir, QObject *parent = nullptr);
    ~SingleInstance() override;

    bool isFirst() const { return m_first; }
    void release();

signals:
    void activated();

private:
    void *m_mutex = nullptr;
    void *m_event = nullptr;
    bool m_first = false;
};

} // namespace ks
