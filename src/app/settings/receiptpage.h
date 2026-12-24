#pragma once

#include "app/settings/page.h"

class QCheckBox;
class QComboBox;

namespace ks {

class Button;
class ReceiptView;
class Segmented;

// Printer, lebar kertas, dan cetak otomatis, dengan pratinjau struknya di samping.
class ReceiptPage : public SettingsPage
{
    Q_OBJECT
public:
    explicit ReceiptPage(AppContext &context);

    QString title() const override { return tr("Struk dan printer"); }
    void refresh() override;
    bool isDirty() const override;
    bool save() override;

    void setPrinterList(std::function<QStringList()> list) { m_printers = std::move(list); } // untuk tes

private:
    ReceiptSettings chosen() const;
    void sync();
    void printSample();

    std::function<QStringList()> m_printers;
    QComboBox *m_printer;
    Segmented *m_paper;
    QCheckBox *m_auto;
    Button *m_sample;
    ReceiptView *m_preview;
};

} // namespace ks
