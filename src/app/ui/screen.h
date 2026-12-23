#pragma once

#include <QWidget>

namespace ks {

// Satu layar penuh di samping menu kiri.
class Screen : public QWidget
{
    Q_OBJECT
public:
    using QWidget::QWidget;

    virtual void refresh() = 0;     // baca ulang data, dipanggil setiap kali layar dibuka
    virtual void retranslate() = 0; // pasang ulang teks setelah bahasa diganti
};

} // namespace ks
