#include "app/dialogs/openshift.h"

#include "app/ui/dialog.h"

#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class OpenDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(OpenShiftDialog)
public:
    OpenDialog(QWidget *parent, AppContext &context) : Dialog(parent, tr("Buka kasir")), m_context(context), m_cash(new MoneyEdit)
    {
        addText(tr("Hitung uang di laci sebelum mulai jualan. Isi 0 kalau lacinya kosong, atau pilih Kembali kalau mau dilewati."));
        m_cash->setObjectName(u"open.cash"_s);
        m_cash->setProperty("size", "large");
        addWidget(new Field(tr("Modal awal"), m_cash));
        addAction(tr("Buka kasir"))->setObjectName(u"open.confirm"_s);
        m_cash->setFocus();
    }

protected:
    void submit() override
    {
        const auto opened = m_cash->isBlank() ? Result<qint64>(ErrorCode::AmountRequired)
                                              : m_context.shifts().open(m_cash->value(), m_context.actor());
        if (opened.ok())
            return accept();
        setError(errorText(opened.error()));
        m_cash->setFocus();
        m_cash->selectAll();
    }

private:
    AppContext &m_context;
    MoneyEdit *m_cash;
};

} // namespace

bool openShiftDialog(QWidget *parent, AppContext &context)
{
    return OpenDialog(parent, context).exec() == QDialog::Accepted;
}

} // namespace ks
