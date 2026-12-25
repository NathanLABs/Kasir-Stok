#pragma once

#include <QWidget>

#include <functional>

class QLineEdit;

namespace ks {

// Satu layar penuh.
class Screen : public QWidget
{
    Q_OBJECT
public:
    using QWidget::QWidget;

    virtual void refresh() {} // baca ulang data, dipanggil setiap kali layar dibuka
    virtual bool acceptsScan() const { return false; } // salah: hasil scan diabaikan dengan pesan
    virtual void scan(const QString &) {}
    virtual QLineEdit *typingTarget() const { return nullptr; } // lihat ScannerFilter::setTypingTarget
    virtual bool isDirty() const { return false; } // ada isian yang belum disimpan
    virtual bool canLeave() { return true; } // false: pengguna masih ingin membereskan isiannya
    virtual void retranslate() // pasang ulang teks setelah bahasa diganti
    {
        for (const auto &apply : m_live)
            apply();
    }

signals:
    void stockChanged(); // angka barang menipis di menu perlu dihitung lagi

protected:
    // Pasang teks sekarang, dan pasang lagi setiap kali bahasa berubah:
    //   live([=] { label->setText(tr("Nama toko")); });
    void live(std::function<void()> apply)
    {
        apply();
        m_live << std::move(apply);
    }

private:
    QList<std::function<void()>> m_live;
};

} // namespace ks
