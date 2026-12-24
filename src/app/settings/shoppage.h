#pragma once

#include "app/settings/page.h"

class QLineEdit;

namespace ks {

class Button;
class Field;
class ImagePicker;

// Nama, alamat, dan gambar yang tampil di struk dan pembayaran QRIS.
class ShopPage : public SettingsPage
{
    Q_OBJECT
public:
    explicit ShopPage(AppContext &context);

    QString title() const override { return tr("Toko"); }
    void refresh() override;
    bool isDirty() const override;
    bool save() override;

private:
    ShopInfo info() const;

    Field *m_nameField;
    QLineEdit *m_name;
    QLineEdit *m_address;
    QLineEdit *m_phone;
    QLineEdit *m_footer;
    ImagePicker *m_logo;
    ImagePicker *m_qris;
    QByteArray m_savedLogo;
    QByteArray m_savedQris;
};

} // namespace ks
