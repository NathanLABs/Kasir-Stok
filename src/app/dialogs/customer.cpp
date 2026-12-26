#include "app/dialogs/customer.h"

#include "app/ui/dialog.h"

#include <QCoreApplication>
#include <QElapsedTimer>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kReadNamesMs = 600;
constexpr int kMostNames = 3;

class CustomerDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(CustomerDialog)
public:
    CustomerDialog(QWidget *parent, AppContext &context, const Customer &draft, const QStringList &similar)
        : Dialog(parent, draft.id ? tr("Ubah pelanggan") : tr("Pelanggan baru")), m_context(context), m_id(draft.id), m_hasSimilar(!similar.isEmpty()), m_name(new QLineEdit),
          m_phone(new QLineEdit)
    {
        if (m_hasSimilar)
            addText(tr("Sudah ada %1. Kalau orangnya sama, pilih Kembali.").arg(similar.first(qMin<qsizetype>(similar.size(), kMostNames)).join(u", "_s)));
        m_name->setObjectName(u"customer.name"_s);
        m_name->setMaxLength(longest::kCustomer);
        m_name->setText(draft.name);
        addWidget(new Field(tr("Nama"), m_name));
        m_phone->setObjectName(u"customer.phone"_s);
        m_phone->setMaxLength(longest::kPhone);
        m_phone->setText(draft.phone);
        addWidget(new Field(tr("Nomor telepon (boleh kosong)"), m_phone));
        addAction(tr("Simpan"))->setObjectName(u"customer.save"_s);
        m_name->setFocus();
    }

    std::optional<Customer> saved;

protected:
    void showEvent(QShowEvent *event) override
    {
        Dialog::showEvent(event);
        m_shown.start();
    }
    void submit() override
    {
        // Enter kedua dari daftar pelanggan jangan langsung menyimpan
        if (m_hasSimilar && m_shown.elapsed() < kReadNamesMs)
            return;
        const auto done = m_context.customers().save({m_id, m_name->text(), m_phone->text()}, m_context.actor());
        if (!done.ok()) {
            setError(errorText(done.error()));
            m_name->setFocus();
            m_name->selectAll();
            return;
        }
        saved = m_context.customers().customer(done.value());
        accept();
    }

private:
    AppContext &m_context;
    const qint64 m_id;
    const bool m_hasSimilar;
    QElapsedTimer m_shown;
    QLineEdit *m_name;
    QLineEdit *m_phone;
};

} // namespace

std::optional<Customer> editCustomer(QWidget *parent, AppContext &context, const Customer &draft, const QStringList &similar)
{
    CustomerDialog dialog(parent, context, draft, similar);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.saved;
}

} // namespace ks
