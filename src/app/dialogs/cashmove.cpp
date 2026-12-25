#include "app/dialogs/cashmove.h"

#include "app/ui/dialog.h"

#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class CashDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(CashMoveDialog)
public:
    CashDialog(QWidget *parent, AppContext &context)
        : Dialog(parent, tr("Catat uang laci")), m_context(context), m_kind(new Segmented), m_amount(new MoneyEdit), m_note(new QLineEdit)
    {
        m_kind->setObjectName(u"cash.kind"_s);
        m_kind->setAccessibleName(tr("Keluar atau masuk"));
        m_kind->setOptions({tr("Uang keluar"), tr("Uang masuk")});
        addWidget(m_kind);
        m_amount->setObjectName(u"cash.amount"_s);
        m_amount->setProperty("size", "large");
        addWidget(new Field(tr("Jumlah"), m_amount));
        m_note->setObjectName(u"cash.note"_s);
        m_note->setMaxLength(80);
        addWidget(new Field(tr("Keterangan"), m_note));
        addAction(tr("Simpan"))->setObjectName(u"cash.save"_s);
        connect(m_kind, &Segmented::changed, this, [this] { giveExample(); });
        giveExample();
        m_amount->setFocus();
    }

protected:
    void submit() override
    {
        const auto saved = m_context.shifts().addCash(m_kind->current() == 0 ? CashKind::Out : CashKind::In, m_amount->value(), m_note->text(),
                                                      m_context.actor());
        if (saved.ok())
            return accept();
        const bool noNote = saved.error().code == ErrorCode::NoteRequired;
        setError(noNote ? tr("Isi keterangannya dulu.") : errorText(saved.error()));
        auto *where = noNote ? m_note : m_amount;
        where->setFocus();
        where->selectAll();
    }

private:
    void giveExample() { m_note->setPlaceholderText(m_kind->current() == 0 ? tr("Misalnya: beli es batu") : tr("Misalnya: tambah uang receh")); }

    AppContext &m_context;
    Segmented *m_kind;
    MoneyEdit *m_amount;
    QLineEdit *m_note;
};

} // namespace

bool cashMoveDialog(QWidget *parent, AppContext &context)
{
    return CashDialog(parent, context).exec() == QDialog::Accepted;
}

} // namespace ks
