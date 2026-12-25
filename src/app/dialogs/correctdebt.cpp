#include "app/dialogs/correctdebt.h"

#include "app/ui/dialog.h"

#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class CorrectDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(CorrectDebtDialog)
public:
    CorrectDialog(QWidget *parent, AppContext &context, const Customer &customer)
        : Dialog(parent, tr("Koreksi kasbon %1").arg(customer.name)), m_context(context), m_customer(customer), m_amount(new MoneyEdit),
          m_note(new QLineEdit)
    {
        addText(tr("Sekarang tercatat %1.").arg(formatRupiah(customer.debt, true)));
        m_amount->setObjectName(u"correct.amount"_s);
        m_amount->setProperty("size", "large");
        addWidget(new Field(tr("Kasbon sebenarnya"), m_amount));
        m_effect = makeLabel({}, "note");
        m_effect->setWordWrap(true);
        addWidget(m_effect);
        m_note->setObjectName(u"correct.note"_s);
        m_note->setMaxLength(120);
        m_note->setPlaceholderText(tr("Misalnya: kasbon lama dari buku"));
        addWidget(new Field(tr("Alasan"), m_note));
        if (!context.isOwner()) {
            m_pin = new PinEdit;
            m_pin->setObjectName(u"correct.pin"_s);
            addWidget(new Field(tr("PIN Pemilik"), m_pin));
        }
        addAction(tr("Simpan koreksi"))->setObjectName(u"correct.save"_s);
        connect(m_amount, &QLineEdit::textChanged, this, [this] { explain(); });
        explain();
        m_amount->setFocus();
    }

protected:
    void submit() override
    {
        // Isian diperiksa sebelum PIN, supaya PIN yang sudah benar tidak perlu diketik dua kali.
        if (m_amount->isBlank())
            return refuse({ErrorCode::AmountRequired}, m_amount);
        if (m_amount->value() == m_customer.debt)
            return refuse({ErrorCode::NothingToChange}, m_amount);
        if (m_note->text().simplified().isEmpty())
            return refuse({ErrorCode::NoteRequired}, m_note);
        auto approvedBy = m_context.user->id;
        if (m_pin) {
            const auto owner = m_context.auth().verifyOwner(m_pin->text());
            if (!owner.ok())
                return refuse(owner.error(), m_pin);
            approvedBy = owner.value().id;
        }
        const auto done = m_context.customers().correctDebt(m_customer.id, m_amount->value(), m_note->text(),
                                                            m_pin ? m_context.actor(approvedBy) : m_context.actor());
        if (!done.ok())
            return refuse(done.error(), m_amount);
        accept();
    }

private:
    void explain()
    {
        const Rupiah change = m_amount->isBlank() ? 0 : m_amount->value() - m_customer.debt;
        m_effect->setVisible(change != 0);
        m_effect->setText(change > 0 ? tr("Kasbonnya bertambah %1. Ini tidak dihitung sebagai omzet.").arg(formatRupiah(change, true))
                                     : tr("Selisihnya dianggap tidak ditagih lagi. Kalau pelanggannya membayar, pakai Terima cicilan."));
    }

    void refuse(const Error &why, QLineEdit *where)
    {
        setError(errorText(why));
        where->setFocus();
        where->selectAll();
    }

    AppContext &m_context;
    const Customer m_customer;
    MoneyEdit *m_amount;
    QLabel *m_effect;
    QLineEdit *m_note;
    PinEdit *m_pin = nullptr;
};

} // namespace

bool correctDebtDialog(QWidget *parent, AppContext &context, const Customer &customer)
{
    return CorrectDialog(parent, context, customer).exec() == QDialog::Accepted;
}

} // namespace ks
