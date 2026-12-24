#include "app/settings/receiptpage.h"

#include "app/receipt/example.h"
#include "app/receipt/receiptview.h"
#include "app/ui/controls.h"
#include "app/ui/secondclick.h"
#include "app/ui/toast.h"

#include <QCheckBox>
#include <QComboBox>
#include <QHBoxLayout>
#include <QPrinterInfo>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

ReceiptPage::ReceiptPage(AppContext &context)
    : SettingsPage(context), m_printers([] { return QPrinterInfo::availablePrinterNames(); }), m_printer(new ComboBox),
      m_paper(new Segmented), m_auto(new QCheckBox), m_sample(new Button({}, nullptr, Button::Kind::White)), m_preview(new ReceiptView)
{
    m_printer->setObjectName(u"receipt.printer"_s);
    m_paper->setObjectName(u"receipt.paper"_s);
    m_auto->setObjectName(u"receipt.auto"_s);
    m_sample->setObjectName(u"receipt.sample"_s);
    m_preview->setObjectName(u"receipt.preview"_s);
    auto *printer = new Field({}, m_printer);
    auto *paper = new Field({}, m_paper);
    auto *note = makeLabel({}, "soft");
    note->setWordWrap(true);
    auto *save = new Button({}, nullptr, Button::Kind::Main);
    save->setObjectName(u"receipt.save"_s);
    for (auto *button : {save, m_sample})
        button->setFixedHeight(46);

    auto *left = new QVBoxLayout;
    left->setSpacing(14);
    auto *card = addCard(left);
    card->addWidget(printer);
    card->addWidget(paper);
    card->addWidget(m_auto);
    card->addWidget(note);
    auto *actions = new QHBoxLayout;
    actions->setSpacing(10);
    actions->addWidget(save);
    actions->addWidget(m_sample);
    actions->addStretch();
    left->addLayout(actions);
    left->addStretch();
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(16);
    layout->addLayout(left, 1);
    layout->addWidget(m_preview, 0, Qt::AlignTop);

    connect(m_printer, &QComboBox::currentIndexChanged, this, &ReceiptPage::sync);
    connect(m_paper, &Segmented::changed, this, &ReceiptPage::sync);
    connect(save, &QPushButton::clicked, this, [this] { this->save(); });
    connect(m_sample, &QPushButton::clicked, this, &ReceiptPage::printSample);
    connect(&m_context.printer(), &ReceiptPrinter::finished, this, [this](qint64 id, const std::optional<Error> &error) {
        if (id == 0 && isVisible())
            toast(this, error ? errorText(*error) : tr("Struk contoh sudah dicetak."));
    });
    live([=, this] {
        printer->setLabel(tr("Printer struk"));
        paper->setLabel(tr("Lebar kertas"));
        m_paper->setOptions({tr("58 mm"), tr("80 mm")});
        m_auto->setText(tr("Cetak otomatis setelah bayar"));
        note->setText(tr("Printernya harus sudah terpasang di Windows. Laci uang dan pemotong kertas diatur lewat driver printernya."));
        save->setLabel(tr("Simpan"));
        m_sample->setLabel(tr("Cetak contoh"));
        if (m_printer->count() > 0)
            m_printer->setItemText(0, tr("Belum ada printer"));
    });
}

void ReceiptPage::refresh()
{
    const auto saved = m_context.settings().receipt();
    {
        const QSignalBlocker quiet(m_printer);
        m_printer->clear();
        m_printer->addItem(tr("Belum ada printer"), QString());
        for (const auto &name : m_printers())
            m_printer->addItem(name, name);
        if (m_printer->findData(saved.printerName) < 0)
            m_printer->addItem(tr("%1 (tidak ditemukan)").arg(saved.printerName), saved.printerName);
        m_printer->setCurrentIndex(m_printer->findData(saved.printerName));
    }
    m_paper->setCurrent(saved.paperMm >= 80 ? 1 : 0);
    m_auto->setChecked(saved.autoPrint);
    sync();
}

ReceiptSettings ReceiptPage::chosen() const
{
    return {m_printer->currentData().toString(), m_paper->current() == 1 ? 80 : 58, m_auto->isChecked()};
}

bool ReceiptPage::isDirty() const
{
    const auto now = chosen(), saved = m_context.settings().receipt();
    return now.printerName != saved.printerName || now.paperMm != saved.paperMm || now.autoPrint != saved.autoPrint;
}

bool ReceiptPage::save()
{
    const auto saved = m_context.settings().setReceipt(chosen());
    toast(this, saved.ok() ? tr("Pengaturan struk disimpan.") : errorText(saved.error()));
    return saved.ok();
}

void ReceiptPage::sync()
{
    m_sample->setEnabled(!chosen().printerName.isEmpty());
    m_printer->setToolTip(m_printer->currentText().toHtmlEscaped()); // kalau namanya tidak muat
    m_preview->setReceipt(exampleReceipt(m_context.settings(), m_context.clock().now(), m_context.user ? m_context.user->name : QString()),
                          chosen().paperMm);
}

void ReceiptPage::printSample()
{
    m_context.printer().print(exampleReceipt(m_context.settings(), m_context.clock().now(), m_context.user->name), chosen());
    ignoreSecondClick(); // klik dua kali bukan dua struk
}

} // namespace ks
