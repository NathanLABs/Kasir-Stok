#include "app/dialogs/discount.h"

#include "app/ui/dialog.h"

#include <QCoreApplication>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class DiscountDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(DiscountDialog)
public:
    DiscountDialog(QWidget *parent, AppContext &context, Rupiah subtotal, Rupiah current)
        : Dialog(parent, tr("Diskon untuk transaksi ini")), m_context(context), m_subtotal(subtotal),
          m_limit(context.settings().cashier().discountLimit), m_value(new MoneyEdit)
    {
        m_value->setObjectName(u"disc.value"_s);
        m_value->setProperty("size", "large");
        m_value->setPlaceholderText(u"0"_s);
        if (current > 0)
            m_value->setValue(current);
        addWidget(new Field(tr("Potongan dalam rupiah"), m_value));
        if (!context.isOwner()) {
            m_pin = new PinEdit;
            m_pin->setObjectName(u"disc.pin"_s);
            m_approval = new QWidget;
            auto *layout = new QVBoxLayout(m_approval);
            layout->setContentsMargins(0, 0, 0, 0);
            layout->setSpacing(10);
            auto *why = makeLabel(tr("Batas diskon kasir %1. Untuk potongan lebih besar, minta PIN Pemilik.").arg(formatRupiah(m_limit, true)));
            why->setWordWrap(true);
            layout->addWidget(why);
            layout->addWidget(new Field(tr("PIN Pemilik"), m_pin));
            addWidget(m_approval);
        }
        addAction(tr("Pakai diskon"));
        connect(m_value, &QLineEdit::textChanged, this, &DiscountDialog::update);
        update();
        m_value->selectAll();
        m_value->setFocus();
    }

    DiscountChoice choice;

protected:
    void submit() override
    {
        choice.amount = m_value->value();
        if (choice.amount > m_subtotal) {
            setError(errorText({ErrorCode::DiscountTooLarge}));
            return;
        }
        if (needsOwner() && m_context.isOwner()) {
            choice.approvedBy = m_context.user->id; // tetap berlaku walau kasir lain yang menyelesaikannya
        } else if (needsOwner()) {
            const auto owner = m_context.auth().verifyOwner(m_pin->text());
            if (!owner.ok()) {
                setError(errorText(owner.error()));
                m_pin->selectAll();
                m_pin->setFocus();
                return;
            }
            choice.approvedBy = owner.value().id;
        }
        accept();
    }

private:
    bool needsOwner() const { return m_value->value() > m_limit; }

    void update()
    {
        setError({});
        if (m_approval)
            m_approval->setVisible(needsOwner());
    }

    AppContext &m_context;
    Rupiah m_subtotal;
    Rupiah m_limit; // potongan terbesar tanpa izin Pemilik
    MoneyEdit *m_value;
    PinEdit *m_pin = nullptr;
    QWidget *m_approval = nullptr;
};

} // namespace

std::optional<DiscountChoice> askDiscount(QWidget *parent, AppContext &context, Rupiah subtotal, Rupiah current)
{
    DiscountDialog dialog(parent, context, subtotal, current);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.choice;
}

} // namespace ks
