#include "app/dialogs/held.h"

#include "app/dialogs/confirm.h"
#include "app/language.h"
#include "app/ui/dialog.h"

#include <QCoreApplication>
#include <QHBoxLayout>
#include <QScrollArea>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class HeldDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(HeldDialog)
public:
    HeldDialog(QWidget *parent, AppContext &context)
        : Dialog(parent, tr("Transaksi yang ditahan")), m_context(context), m_scroll(makeScroll())
    {
        addWidget(m_scroll);
        fill();
    }

    static QString labelPrompt() { return tr("Tahan transaksi ini"); }
    static QString labelField() { return tr("Nama pembeli (boleh kosong)"); }
    static QString labelAction() { return tr("Tahan"); }

    QString token;

private:
    void fill()
    {
        auto *list = new QWidget;
        auto *rows = new QVBoxLayout(list);
        rows->setContentsMargins(0, 0, 0, 0);
        rows->setSpacing(8);
        const auto held = m_context.drafts().held();
        for (int i = 0; i < held.size(); ++i) {
            const auto &cart = held[i].cart;
            const auto name = cart.label.isEmpty() ? tr("Tanpa nama") : cart.label;
            auto *row = makePanel("quiet", list);
            auto *layout = new QHBoxLayout(row);
            layout->setContentsMargins(16, 10, 10, 10);
            layout->setSpacing(8);
            auto *texts = new QVBoxLayout;
            texts->setSpacing(0);
            auto *title = makeLabel(name, "strong");
            title->setWordWrap(true);
            title->setMinimumWidth(1); // tombolnya tetap di tempatnya
            texts->addWidget(title);
            texts->addWidget(makeLabel(tr("%1, %2 barang, %3").arg(uiTime(held[i].at), QString::number(cart.lines.size()),
                                                                 formatRupiah(m_context.sales().price(cart).total, true)),
                                       "note"));
            layout->addLayout(texts, 1);
            auto *discard = new Button(tr("Buang"), row, Button::Kind::Danger);
            discard->setObjectName(u"held.discard.%1"_s.arg(i));
            connect(discard, &QPushButton::clicked, this, [this, name, token = cart.token] {
                if (confirm(this, tr("Buang keranjang %1?").arg(name), tr("Isinya dihapus dan stok tidak berubah."),
                            tr("Buang keranjang"), Button::Kind::DangerFill)) {
                    (void)m_context.drafts().discard(token);
                    fill();
                }
            });
            auto *open = new Button(tr("Buka"), row, Button::Kind::Main);
            open->setObjectName(u"held.open.%1"_s.arg(i));
            connect(open, &QPushButton::clicked, this, [this, chosen = cart.token] {
                token = chosen;
                accept();
            });
            layout->addWidget(discard);
            layout->addWidget(open);
            rows->addWidget(row);
        }
        if (held.isEmpty())
            rows->addWidget(makeLabel(tr("Tidak ada transaksi yang ditahan"), "soft"));
        rows->addStretch();
        setScrollContent(m_scroll, list);
        m_scroll->setFixedHeight(qBound(60, list->sizeHint().height() + 4, 380));
    }

    AppContext &m_context;
    QScrollArea *m_scroll;
};

} // namespace

std::optional<QString> askHoldLabel(QWidget *parent, const QString &previous)
{
    Dialog dialog(parent, HeldDialog::labelPrompt());
    auto *label = new QLineEdit;
    label->setObjectName(u"hold.label"_s);
    label->setMaxLength(40);
    label->setText(previous);
    label->selectAll();
    dialog.addWidget(new Field(HeldDialog::labelField(), label));
    dialog.addAction(HeldDialog::labelAction())->setKeyHint(u"Enter"_s);
    label->setFocus();
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return label->text();
}

std::optional<QString> chooseHeld(QWidget *parent, AppContext &context)
{
    HeldDialog dialog(parent, context);
    if (dialog.exec() != QDialog::Accepted || dialog.token.isEmpty())
        return {};
    return dialog.token;
}

} // namespace ks
