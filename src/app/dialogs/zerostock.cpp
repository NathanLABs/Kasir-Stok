#include "app/dialogs/zerostock.h"

#include "app/dialogs/confirm.h"
#include "app/ui/dialog.h"

#include <QCoreApplication>
#include <QHBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class ZeroStockDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(ZeroStockDialog)
public:
    ZeroStockDialog(QWidget *parent, AppContext &context, const Item &item)
        : Dialog(parent, tr("Stok %1 tercatat habis").arg(item.name)), m_context(context), m_item(item), m_qty(new QtyEdit)
    {
        const bool owner = context.isOwner();
        addText(owner ? tr("Kalau barangnya masih ada di rak, isi jumlahnya di sini. Perubahannya tercatat di riwayat stok.")
                      : tr("Kalau barangnya masih ada di rak, minta Pemilik menambah stoknya di sini. Perubahannya tercatat di riwayat stok."));
        m_qty->setObjectName(u"zero.qty"_s);
        m_qty->setKind(item.kind);
        auto *row = new QHBoxLayout;
        row->setSpacing(12);
        row->addWidget(new Field(tr("Jumlah di rak (%1)").arg(item.base().name), m_qty));
        if (!item.hasCost) {
            m_cost = new MoneyEdit;
            m_cost->setObjectName(u"zero.cost"_s);
            row->addWidget(new Field(tr("Harga modal per %1").arg(item.base().name), m_cost));
        }
        addLayout(row);
        if (!owner) {
            m_pin = new PinEdit;
            m_pin->setObjectName(u"zero.pin"_s);
            addWidget(new Field(tr("PIN Pemilik"), m_pin));
        }
        addAction(tr("Tambah stok dan jual"));
        m_qty->setFocus();
    }

protected:
    void submit() override
    {
        const auto fail = [&](const Error &error, QLineEdit *where) {
            setError(errorText(error));
            where->selectAll();
            where->setFocus();
        };
        const auto qty = m_qty->value();
        if (!qty)
            return fail({ErrorCode::InvalidQty}, m_qty);
        if (m_cost && m_cost->isBlank())
            return fail({ErrorCode::CostRequired}, m_cost);
        const auto cost = m_cost ? std::optional(m_cost->value()) : std::nullopt;
        if (cost && *cost <= kMaxPrice && !confirmCost(this, m_item, *cost)) {
            m_cost->selectAll();
            m_cost->setFocus();
            return;
        }
        std::optional<qint64> approved;
        if (m_pin) {
            const auto owner = m_context.auth().verifyOwner(m_pin->text());
            if (!owner.ok())
                return fail(owner.error(), m_pin);
            approved = owner.value().id;
        }
        const auto saved = m_context.stock().correctTo(m_item.id, *qty, CorrectionReason::Miscount, tr("Ditambah dari layar Kasir"), cost,
                                                       m_context.actor(approved));
        if (!saved.ok())
            return fail(saved.error(), saved.error().code == ErrorCode::CostTooHigh ? static_cast<QLineEdit *>(m_cost) : m_qty);
        accept();
    }

private:
    AppContext &m_context;
    Item m_item;
    QtyEdit *m_qty;
    MoneyEdit *m_cost = nullptr;
    PinEdit *m_pin = nullptr;
};

} // namespace

bool addMissingStock(QWidget *parent, AppContext &context, const Item &item)
{
    return ZeroStockDialog(parent, context, item).exec() == QDialog::Accepted;
}

} // namespace ks
