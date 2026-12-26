#include "app/dialogs/returnsale.h"

#include "app/dialogs/confirm.h"
#include "app/reasons.h"

#include <QCoreApplication>
#include <QEvent>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class ReturnDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(ReturnDialog)
public:
    ReturnDialog(QWidget *parent, AppContext &context, const Receipt &receipt)
        : Dialog(parent, tr("Retur barang dari %1?").arg(receiptNumber(receipt.number))), m_context(context), m_receipt(receipt)
    {
        setContentWidth(780);
        addText(context.isOwner() ? tr("Pilih barang yang dikembalikan. Stoknya kembali dan omzet hari ini berkurang.")
                                  : tr("Pilih barang yang dikembalikan. Stoknya kembali."));
        auto *left = new QVBoxLayout;
        left->setSpacing(12);
        left->addWidget(buildLines());
        auto *money = makePanel("quiet");
        m_money = makeLabel({}, "strong");
        m_money->setWordWrap(true);
        m_money->setMinimumWidth(1);
        auto *inside = new QVBoxLayout(money);
        inside->setContentsMargins(16, 12, 16, 12);
        inside->addWidget(m_money);
        left->addWidget(money);
        left->addStretch();

        auto *columns = new QHBoxLayout;
        columns->setSpacing(24);
        columns->addLayout(left, 1);
        columns->addWidget(buildReason());
        addLayout(columns);
        addAction(tr("Terima retur"))->setObjectName(u"return.confirm"_s);
        sync();
        if (!m_lines.isEmpty())
            m_lines.first().edit->setFocus();
    }

    std::optional<Refund> saved;

protected:
    void submit() override
    {
        // cek isian dulu, baru PIN
        auto wanted = input();
        const auto wrong = wrongLine();
        if (wrong)
            return refuse({ErrorCode::InvalidQty}, wrong);
        if (const auto preview = m_context.returns().preview(wanted); !preview.ok())
            return refuse(preview.error(), m_lines.isEmpty() ? nullptr : m_lines.first().edit);
        if (m_reason->currentIndex() < 0) {
            setError(tr("Pilih alasannya dulu."));
            return m_reason->setFocus();
        }
        if (wanted.reason == ReturnReason::Other && wanted.note.simplified().isEmpty())
            return refuse({ErrorCode::NoteRequired}, m_note);
        auto approvedBy = m_context.user->id;
        if (m_pin) {
            const auto owner = m_context.auth().verifyOwner(m_pin->text());
            if (!owner.ok())
                return refuse(owner.error(), m_pin);
            approvedBy = owner.value().id;
        }
        auto done = m_context.returns().save(wanted, m_context.actor(approvedBy));
        if (!done.ok() && done.error().code == ErrorCode::ClockBehind && confirmClock(this)) {
            wanted.clockApproved = true;
            done = m_context.returns().save(wanted, m_context.actor(approvedBy));
        }
        if (!done.ok())
            return refuse(done.error(), nullptr);
        saved = done.value();
        accept();
    }

    bool eventFilter(QObject *object, QEvent *event) override
    {
        if (event->type() == QEvent::FocusIn)
            reveal(qobject_cast<QWidget *>(object));
        return Dialog::eventFilter(object, event);
    }

private:
    struct Line
    {
        qint64 id = 0;
        QtyEdit *edit = nullptr;
    };

    QWidget *buildLines()
    {
        auto *list = new QWidget;
        auto *rows = new QVBoxLayout(list);
        rows->setContentsMargins(0, 0, 8, 0);
        rows->setSpacing(8);
        for (const auto &line : m_context.returns().lines(m_receipt.saleId)) {
            const Milli left = line.baseQty - line.returnedQty;
            if (left <= 0)
                continue;
            const int index = int(m_lines.size());
            auto *name = makeLabel(line.itemName + u", "_s + line.soldAs, "strong");
            name->setWordWrap(true);
            name->setMinimumWidth(1);
            auto rest = tr("dari %1 %2").arg(formatQty(left), line.baseUnit);
            if (line.returnedQty > 0)
                rest += u", "_s + tr("%1 sudah kembali").arg(formatQty(line.returnedQty));
            auto *texts = new QVBoxLayout;
            texts->setSpacing(0);
            texts->addWidget(name);
            texts->addWidget(makeLabel(rest, "note"));
            auto *edit = new QtyEdit;
            edit->setObjectName(u"return.line%1"_s.arg(index));
            edit->setAccessibleName(tr("%1, banyaknya yang dikembalikan").arg(line.itemName));
            edit->setKind(line.kind);
            edit->setZeroAllowed(true);
            edit->setPlaceholderText(u"0"_s);
            edit->setFixedWidth(84);
            edit->installEventFilter(this);
            connect(edit, &QLineEdit::textChanged, this, [this] { sync(); });
            auto *all = new Button(tr("Semua"));
            all->setObjectName(u"return.all%1"_s.arg(index));
            all->setAccessibleDescription(line.itemName);
            connect(all, &QPushButton::clicked, this, [edit, left] { edit->setValue(left); });
            auto *row = new QHBoxLayout;
            row->setSpacing(10);
            row->addLayout(texts, 1);
            row->addWidget(edit);
            row->addWidget(all);
            rows->addLayout(row);
            m_lines << Line{line.saleLineId, edit};
        }
        rows->addStretch();
        auto *scroll = makeScroll(list);
        scroll->setFixedHeight(qBound(60, list->sizeHint().height() + 4, 250));
        return scroll;
    }

    QWidget *buildReason()
    {
        auto *side = new QWidget;
        side->setFixedWidth(300);
        auto *layout = new QVBoxLayout(side);
        layout->setContentsMargins(0, 0, 0, 0);
        layout->setSpacing(12);
        m_reason = new ComboBox;
        m_reason->setObjectName(u"return.reason"_s);
        m_reason->setPlaceholderText(tr("Pilih alasannya")); // sengaja kosong, harus dipilih dulu
        for (const auto reason : {ReturnReason::Damaged, ReturnReason::WrongItem, ReturnReason::ChangedMind, ReturnReason::Other})
            m_reason->addItem(returnReasonText(reason), int(reason));
        m_reason->setCurrentIndex(-1);
        layout->addWidget(new Field(tr("Alasan"), m_reason));
        m_effect = makeLabel({}, "note");
        m_effect->setWordWrap(true);
        layout->addWidget(m_effect);
        m_note = new QLineEdit;
        m_note->setObjectName(u"return.note"_s);
        m_note->setMaxLength(120);
        m_noteField = new Field(tr("Tulis alasannya"), m_note);
        layout->addWidget(m_noteField);
        m_refund = new Segmented;
        m_refund->setObjectName(u"return.refund"_s);
        m_refund->setAccessibleName(tr("Uangnya kembali lewat"));
        m_refund->setOptions({payMethodText(PayMethod::Cash), payMethodText(PayMethod::Transfer)});
        auto *refund = new Field(tr("Uangnya kembali lewat"), m_refund);
        refund->setVisible(m_receipt.method != PayMethod::Debt);
        layout->addWidget(refund);
        if (!m_context.isOwner()) {
            m_pin = new PinEdit;
            m_pin->setObjectName(u"return.pin"_s);
            layout->addWidget(new Field(tr("PIN Pemilik"), m_pin));
        }
        layout->addStretch();
        connect(m_reason, &QComboBox::currentIndexChanged, this, [this] {
            setError({});
            sync();
            if (reason() == ReturnReason::Other)
                m_note->setFocus();
        });
        connect(m_refund, &Segmented::changed, this, [this] { sync(); });
        return side;
    }

    ReturnReason reason() const { return ReturnReason(qMax(0, m_reason->currentData().toInt())); }

    QtyEdit *wrongLine() const
    {
        for (const auto &line : m_lines) {
            if (!line.edit->text().isEmpty() && !line.edit->value())
                return line.edit;
        }
        return nullptr;
    }

    ReturnInput input() const
    {
        ReturnInput in{m_receipt.saleId, {}, reason(), m_note->text(), m_refund->current() == 1 ? PayMethod::Transfer : PayMethod::Cash};
        for (const auto &line : m_lines) {
            if (const Milli qty = line.edit->value().value_or(0); qty > 0)
                in.lines << ReturnLine{line.id, qty};
        }
        return in;
    }

    void sync()
    {
        const bool chosen = m_reason->currentIndex() >= 0;
        m_effect->setVisible(chosen);
        m_effect->setText(reason() == ReturnReason::Damaged ? tr("Barangnya tidak dijual lagi, jadi langsung dicatat Rusak.")
                                                            : tr("Barangnya masuk stok lagi dan bisa dijual."));
        m_noteField->setVisible(chosen && reason() == ReturnReason::Other);

        const auto preview = wrongLine() ? Result<Refund>(ErrorCode::InvalidQty) : m_context.returns().preview(input());
        m_money->setText(preview.ok() ? refundText(preview.value(), m_receipt.customer) + (preview.value().forgiven > 0 ? u' ' + forgivenText(preview.value()) : QString())
                         : preview.error().code == ErrorCode::NothingToReturn ? tr("Uang yang dikembalikan tampil di sini.")
                                                                              : errorText(preview.error()));
    }

    void refuse(const Error &why, QLineEdit *where)
    {
        setError(errorText(why));
        if (where) {
            where->setFocus();
            where->selectAll();
        }
    }

    AppContext &m_context;
    const Receipt m_receipt;
    QList<Line> m_lines;
    QLabel *m_money = nullptr;
    QComboBox *m_reason = nullptr;
    QLabel *m_effect = nullptr;
    QLineEdit *m_note = nullptr;
    Field *m_noteField = nullptr;
    Segmented *m_refund = nullptr;
    PinEdit *m_pin = nullptr;
};

} // namespace

std::optional<Refund> returnSaleDialog(QWidget *parent, AppContext &context, const Receipt &receipt)
{
    ReturnDialog dialog(parent, context, receipt);
    dialog.exec();
    return dialog.saved;
}

} // namespace ks
