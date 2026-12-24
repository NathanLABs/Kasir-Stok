#include "app/dialogs/quantity.h"

#include "app/ui/dialog.h"
#include "core/pricing.h"

#include <QCoreApplication>
#include <QHBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class QuantityDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(QuantityDialog)
public:
    QuantityDialog(QWidget *parent, const Item &item, qint64 unitId, std::optional<Milli> current, Rupiah step,
                   const std::function<Result<void>(const QuantityChoice &)> &check)
        : Dialog(parent, {}), m_item(item), m_step(step), m_check(check), m_units(new Segmented), m_quick(new QWidget),
          m_value(new QtyEdit), m_sum(makeLabel({}, "soft"))
    {
        QStringList names;
        int chosen = 0;
        for (int i = 0; i < item.units.size(); ++i) {
            names << item.units[i].name;
            if (item.units[i].id == unitId)
                chosen = i;
        }
        m_units->setObjectName(u"qty.unit"_s);
        m_units->setOptions(names);
        m_units->setCurrent(chosen);
        m_units->setVisible(names.size() > 1);
        addWidget(m_units);

        auto *quick = new QHBoxLayout(m_quick);
        quick->setContentsMargins(0, 0, 0, 0);
        quick->setSpacing(8);
        const Milli weights[] = {250, 500, 1000, 2000};
        for (int i = 0; i < 4; ++i) {
            auto *button = new Button(formatQty(weights[i]), m_quick, Button::Kind::Quick);
            button->setObjectName(u"qty.quick.%1"_s.arg(i));
            button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
            connect(button, &QPushButton::clicked, this, [this, weight = weights[i]] {
                m_value->setValue(weight);
                m_value->setFocus();
                updateSum();
            });
            quick->addWidget(button);
        }
        addWidget(m_quick);

        m_value->setObjectName(u"qty.value"_s);
        m_value->setProperty("size", "large");
        m_field = new Field({}, m_value);
        addWidget(m_field);
        m_sum->setObjectName(u"qty.sum"_s);
        addWidget(m_sum);
        addAction(current ? tr("Ubah banyaknya") : tr("Masukkan keranjang"))->setKeyHint(u"Enter"_s);

        if (current)
            m_value->setValue(*current);
        connect(m_units, &Segmented::changed, this, &QuantityDialog::unitChanged);
        connect(m_units, &Segmented::clicked, m_value, qOverload<>(&QWidget::setFocus));
        connect(m_value, &QLineEdit::textChanged, this, &QuantityDialog::updateSum);
        unitChanged();
    }

    QuantityChoice choice() const { return {unit().id, m_value->value().value_or(0)}; }

protected:
    void submit() override
    {
        if (!m_value->value()) {
            fail(errorText({ErrorCode::InvalidQty}));
            return;
        }
        if (const auto checked = m_check(choice()); !checked.ok()) {
            fail(errorText(checked.error()));
            return;
        }
        accept();
    }

private:
    const ItemUnit &unit() const { return m_item.units[m_units->current()]; }
    bool measured() const { return m_item.kind != SellKind::Count && unit().isBase; } // timbangan atau takaran, bukan kemasan

    void fail(const QString &text)
    {
        setError(text);
        m_value->selectAll();
        m_value->setFocus();
    }

    void unitChanged()
    {
        setTitle(tr("%1, berapa %2?").arg(m_item.name, unit().name));
        m_quick->setVisible(measured());
        m_value->setKind(measured() ? m_item.kind : SellKind::Count);
        m_value->setPlaceholderText(measured() ? tr("Contoh: 0,75") : QString());
        m_field->setLabel(!measured()                          ? tr("Banyaknya")
                          : m_item.kind == SellKind::Weight ? tr("Berat dalam %1").arg(unit().name)
                                                            : tr("Banyaknya dalam %1").arg(unit().name));
        updateSum();
        m_value->selectAll();
        m_value->setFocus();
    }

    void updateSum()
    {
        setError({});
        const auto qty = m_value->value();
        const auto stock = formatQty(m_item.stockQty) + u' ' + m_item.base().name;
        m_sum->setText(qty ? u"%1 %2 × %3 = %4"_s.arg(formatQty(*qty), unit().name, formatRupiah(unit().price),
                                                      formatRupiah(lineTotal(unit().price, *qty, measured() ? m_step : 0), true))
                           : tr("Harga %1 per %2, stok %3").arg(formatRupiah(unit().price), unit().name, stock));
    }

    Item m_item;
    Rupiah m_step;
    std::function<Result<void>(const QuantityChoice &)> m_check;
    Segmented *m_units;
    QWidget *m_quick;
    QtyEdit *m_value;
    Field *m_field;
    QLabel *m_sum;
};

} // namespace

std::optional<QuantityChoice> askQuantity(QWidget *parent, const Item &item, qint64 unitId, std::optional<Milli> current,
                                          Rupiah weighStep, const std::function<Result<void>(const QuantityChoice &)> &check)
{
    QuantityDialog dialog(parent, item, unitId, current, weighStep, check);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.choice();
}

} // namespace ks
