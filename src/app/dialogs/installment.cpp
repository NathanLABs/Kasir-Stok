#include "app/dialogs/installment.h"

#include "app/reasons.h"
#include "app/ui/dialog.h"

#include <QCoreApplication>
#include <QHBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class InstallmentDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(InstallmentDialog)
public:
    InstallmentDialog(QWidget *parent, AppContext &context, const Customer &customer)
        : Dialog(parent, tr("Terima cicilan dari %1").arg(customer.name)), m_context(context), m_customer(customer), m_amount(new MoneyEdit),
          m_method(new Segmented)
    {
        addText(tr("Sisa kasbonnya %1.").arg(formatRupiah(customer.debt, true)));
        m_amount->setObjectName(u"installment.amount"_s);
        m_amount->setProperty("size", "large");
        auto *all = new Button(tr("Lunas", "tombol"));
        all->setObjectName(u"installment.all"_s);
        all->setAccessibleDescription(tr("Isi sebesar sisa kasbonnya"));
        auto *row = new QHBoxLayout;
        row->setSpacing(10);
        row->addWidget(new Field(tr("Uang yang diterima"), m_amount), 1);
        row->addWidget(all, 0, Qt::AlignBottom);
        addLayout(row);
        m_method->setObjectName(u"installment.method"_s);
        m_method->setAccessibleName(tr("Cara bayar"));
        m_method->setOptions({payMethodText(PayMethod::Cash), payMethodText(PayMethod::Qris), payMethodText(PayMethod::Transfer)});
        addWidget(m_method);
        addAction(tr("Simpan cicilan"))->setObjectName(u"installment.save"_s);
        connect(all, &QPushButton::clicked, this, [this] {
            m_amount->setValue(m_customer.debt);
            m_amount->setFocus();
        });
        m_amount->setFocus();
    }

    std::optional<Installment> saved;

protected:
    void submit() override
    {
        const Rupiah amount = m_amount->value();
        const auto paid = m_context.customers().payInstallment(m_customer.id, amount, PayMethod(m_method->current()), m_context.actor());
        if (!paid.ok()) {
            setError(errorText(paid.error()));
            m_amount->setFocus();
            m_amount->selectAll();
            return;
        }
        saved = {amount, paid.value()};
        accept();
    }

private:
    AppContext &m_context;
    const Customer m_customer;
    MoneyEdit *m_amount;
    Segmented *m_method;
};

} // namespace

std::optional<Installment> receiveInstallment(QWidget *parent, AppContext &context, const Customer &customer)
{
    InstallmentDialog dialog(parent, context, customer);
    dialog.exec();
    return dialog.saved;
}

} // namespace ks
