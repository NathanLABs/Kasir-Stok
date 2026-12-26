#include "app/dialogs/voidsale.h"

#include "app/reasons.h"
#include "app/ui/dialog.h"

#include <QComboBox>
#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class VoidDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(VoidDialog)
public:
    VoidDialog(QWidget *parent, AppContext &context, const Receipt &receipt)
        : Dialog(parent, tr("Batalkan transaksi %1?").arg(receiptNumber(receipt.number))), m_context(context), m_receipt(receipt),
          m_reason(new ComboBox), m_note(new QLineEdit), m_refund(new Segmented)
    {
        const auto total = formatRupiah(receipt.total, true);
        addText(tr("Stok %n barang kembali dan %1 tidak dihitung di laporan. Catatan transaksinya tetap ada.", nullptr, int(receipt.lines.size()))
                    .arg(total));
        const bool cash = receipt.method == PayMethod::Cash || receipt.method == PayMethod::Debt;
        if (const auto back = context.sales().voidPreview(receipt.saleId, PayMethod::Cash); cash && back.ok()) {
            addText(refundText(back.value(), receipt.customer));
            if (back.value().forgiven > 0)
                addText(forgivenText(back.value()));
        }
        m_refund->setObjectName(u"void.refund"_s);
        m_refund->setOptions({tr("Tunai"), tr("Transfer")});
        m_refund->setCurrent(0);
        auto *refund = new Field(tr("Kembalikan %1 ke pembeli lewat").arg(total), m_refund);
        addWidget(refund);
        refund->setVisible(!cash);

        m_reason->setObjectName(u"void.reason"_s);
        for (const auto reason : {VoidReason::WrongItem, VoidReason::CustomerCancelled, VoidReason::WrongMethod, VoidReason::Other})
            m_reason->addItem(voidReasonText(reason), int(reason));
        addWidget(new Field(tr("Alasan"), m_reason));
        m_note->setObjectName(u"void.note"_s);
        m_note->setMaxLength(120);
        m_noteField = new Field(tr("Tulis alasannya"), m_note);
        m_noteField->hide();
        addWidget(m_noteField);
        connect(m_reason, &QComboBox::currentIndexChanged, this, [this] {
            m_noteField->setVisible(reason() == VoidReason::Other);
            setError({});
            if (reason() == VoidReason::Other)
                m_note->setFocus();
        });
        if (!context.isOwner()) {
            m_pin = new PinEdit;
            m_pin->setObjectName(u"void.pin"_s);
            addWidget(new Field(tr("PIN Pemilik"), m_pin));
        }
        addAction(tr("Batalkan transaksi"), Button::Kind::DangerFill)->setObjectName(u"void.confirm"_s);
        m_reason->setFocus();
    }

protected:
    void submit() override
    {
        // cek alasan dulu, baru PIN
        if (reason() == VoidReason::Other && m_note->text().simplified().isEmpty())
            return refuse(errorText({ErrorCode::NoteRequired}), m_note);
        auto approvedBy = m_context.user->id;
        if (m_pin) {
            const auto owner = m_context.auth().verifyOwner(m_pin->text());
            if (!owner.ok())
                return refuse(errorText(owner.error()), m_pin);
            approvedBy = owner.value().id;
        }
        const auto refund = m_receipt.method != PayMethod::Cash && m_receipt.method != PayMethod::Debt && m_refund->current() == 1 ? PayMethod::Transfer : PayMethod::Cash;
        const auto done = m_context.sales().voidSale(m_receipt.saleId, reason(), m_note->text(), refund, m_context.actor(approvedBy));
        if (!done.ok())
            return refuse(errorText(done.error()), m_reason);
        saved = done.value();
        accept();
    }

public:
    std::optional<Refund> saved;

private:
    VoidReason reason() const { return VoidReason(m_reason->currentData().toInt()); }
    void refuse(const QString &why, QWidget *where)
    {
        setError(why);
        if (auto *edit = qobject_cast<QLineEdit *>(where))
            edit->selectAll();
        where->setFocus();
    }

    AppContext &m_context;
    const Receipt m_receipt;
    QComboBox *m_reason;
    QLineEdit *m_note;
    Field *m_noteField;
    Segmented *m_refund;
    PinEdit *m_pin = nullptr;
};

} // namespace

std::optional<Refund> voidSaleDialog(QWidget *parent, AppContext &context, const Receipt &receipt)
{
    VoidDialog dialog(parent, context, receipt);
    dialog.exec();
    return dialog.saved;
}

} // namespace ks
