#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QVBoxLayout;

namespace ks {

// Satu bagian di layar Pengaturan.
class SettingsPage : public Screen
{
    Q_OBJECT
public:
    explicit SettingsPage(AppContext &context) : m_context(context) {}

    virtual QString title() const = 0;
    virtual bool isDirty() const { return false; }
    virtual bool save() { return true; } // false: ada isian yang harus dibetulkan
    bool canLeave() override;

signals:
    void shopChanged(); // nama toko tampil juga di judul jendela
    void restored();    // seluruh datanya diganti, semua orang harus masuk lagi

protected:
    // Lembar putih berjudul, disusun ke bawah.
    static QVBoxLayout *addCard(QVBoxLayout *page, QWidget *title = nullptr);

    AppContext &m_context;
};

} // namespace ks
