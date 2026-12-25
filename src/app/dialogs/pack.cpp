#include "app/dialogs/pack.h"

#include "app/ui/dialog.h"
#include "app/ui/flowlayout.h"
#include "app/ui/theme.h"
#include "core/settings.h"

#include <QCoreApplication>
#include <QHBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class PackDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(PackDialog)
public:
    PackDialog(QWidget *parent, SellKind kind, const QString &baseUnit, const std::optional<ItemUnit> &current, const QStringList &taken)
        : Dialog(parent, current ? tr("Ubah kemasan") : tr("Tambah kemasan")), m_kind(kind), m_taken(taken), m_other(new QLineEdit),
          m_size(new QtyEdit), m_price(new MoneyEdit), m_barcode(new QLineEdit)
    {
        if (current)
            choice.unit = *current;
        auto *names = new QWidget;
        auto *flow = new FlowLayout(names, 6);
        auto list = kind == SellKind::Count    ? QStringList{tr("dus"), tr("renceng"), tr("lusin"), tr("krat"), tr("karung")}
                    : kind == SellKind::Weight ? QStringList{tr("karung"), tr("dus"), tr("peti")}
                                               : QStringList{tr("jeriken"), tr("drum"), tr("dus")};
        list << tr("Lainnya", "satuan");
        for (int i = 0; i < list.size(); ++i) {
            auto *chip = new Button(list[i], names, Button::Kind::SmallChip);
            chip->setObjectName(u"pack.name.%1"_s.arg(i));
            chip->setChipColor(theme::color(theme::Token::Background));
            connect(chip, &QPushButton::clicked, this, [this, i] { pickName(i, true); });
            flow->addWidget(chip);
            m_names << chip;
        }
        addWidget(names);
        m_other->setObjectName(u"pack.otherName"_s);
        m_other->setMaxLength(longest::kUnitName);
        m_otherField = new Field(tr("Nama kemasan"), m_other);
        addWidget(m_otherField);

        m_size->setObjectName(u"pack.size"_s);
        m_size->setKind(kind);
        m_price->setObjectName(u"pack.price"_s);
        m_price->setPlaceholderText(u"0"_s);
        auto *numbers = new QHBoxLayout;
        numbers->setSpacing(12);
        numbers->addWidget(new Field(tr("Isi (%1)").arg(baseUnit), m_size));
        numbers->addWidget(new Field(tr("Harga jual"), m_price));
        addLayout(numbers);
        m_barcode->setObjectName(u"pack.barcode"_s);
        m_barcode->setPlaceholderText(tr("Scan di sini"));
        addWidget(new Field(tr("Barcode kemasan (boleh kosong)"), m_barcode));

        if (current) {
            auto *remove = addChoice(tr("Hapus kemasan"), Button::Kind::Danger);
            remove->setObjectName(u"pack.remove"_s);
            connect(remove, &QPushButton::clicked, this, [this] {
                choice.removed = true;
                accept();
            });
            m_size->setValue(current->factor);
            m_price->setValue(current->price);
            m_barcode->setText(current->barcode);
        }
        addAction(current ? tr("Pakai") : tr("Tambah"));

        int start = 0;
        if (current) {
            start = int(list.indexOf(current->name));
            if (start < 0 || start == list.size() - 1) {
                start = int(list.size()) - 1;
                m_other->setText(current->name);
            }
        } else {
            while (start < list.size() - 1 && taken.contains(list[start], Qt::CaseInsensitive))
                ++start;
        }
        pickName(start, false);
        for (auto *edit : {m_other, static_cast<QLineEdit *>(m_size), static_cast<QLineEdit *>(m_price), m_barcode})
            connect(edit, &QLineEdit::textEdited, this, [this] { setError({}); });
        m_size->setFocus();
        m_size->selectAll();
    }

    PackChoice choice;

protected:
    void submit() override
    {
        const auto name = (isOther() ? m_other->text() : m_names[m_picked]->label()).simplified();
        if (name.isEmpty())
            return refuse({ErrorCode::NameRequired}, m_other);
        if (m_taken.contains(name, Qt::CaseInsensitive))
            return refuse({ErrorCode::NameTaken, {name}}, isOther() ? m_other : nullptr);
        const auto size = m_size->value();
        if (!size || *size <= 0 || *size == 1000 || (m_kind == SellKind::Count && *size < 1000))
            return refuse({ErrorCode::InvalidQty}, m_size);
        if (m_price->value() <= 0)
            return refuse({ErrorCode::PriceRequired}, m_price);
        if (m_price->value() > kMaxPrice)
            return refuse({ErrorCode::PriceTooHigh}, m_price);
        choice.unit.name = name;
        choice.unit.factor = *size;
        choice.unit.price = m_price->value();
        choice.unit.barcode = m_barcode->text().simplified();
        accept();
    }

private:
    bool isOther() const { return m_picked == m_names.size() - 1; }
    void pickName(int index, bool byUser)
    {
        m_picked = index;
        for (int i = 0; i < m_names.size(); ++i)
            m_names[i]->setChecked(i == index);
        m_otherField->setVisible(isOther());
        setError({});
        if (m_kind == SellKind::Count && m_names[index]->label() == tr("lusin") && m_size->text().isEmpty())
            m_size->setValue(12'000);
        if (byUser)
            (isOther() ? m_other : static_cast<QLineEdit *>(m_size->text().isEmpty() ? static_cast<QLineEdit *>(m_size) : m_price))->setFocus();
    }
    void refuse(const Error &error, QLineEdit *where)
    {
        setError(errorText(error));
        if (where) {
            where->setFocus();
            where->selectAll();
        }
    }

    SellKind m_kind;
    QStringList m_taken;
    QList<Button *> m_names;
    int m_picked = 0;
    QLineEdit *m_other;
    Field *m_otherField;
    QtyEdit *m_size;
    MoneyEdit *m_price;
    QLineEdit *m_barcode;
};

} // namespace

std::optional<PackChoice> askPack(QWidget *parent, SellKind kind, const QString &baseUnit, const std::optional<ItemUnit> &current,
                                  const QStringList &takenNames)
{
    PackDialog dialog(parent, kind, baseUnit, current, takenNames);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.choice;
}

} // namespace ks
