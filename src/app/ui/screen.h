#pragma once

#include <QWidget>

#include <functional>

class QLineEdit;

namespace ks {

class Screen : public QWidget
{
    Q_OBJECT
public:
    using QWidget::QWidget;

    virtual void refresh() {}
    virtual bool acceptsScan() const { return false; }
    virtual void scan(const QString &) {}
    virtual QLineEdit *typingTarget() const { return nullptr; }
    virtual bool isDirty() const { return false; }
    virtual bool canLeave() { return true; }
    virtual void retranslate()
    {
        for (const auto &apply : m_live)
            apply();
    }

signals:
    void stockChanged();

protected:
    // dijalankan lagi tiap ganti bahasa
    void live(std::function<void()> apply)
    {
        apply();
        m_live << std::move(apply);
    }

private:
    QList<std::function<void()>> m_live;
};

} // namespace ks
