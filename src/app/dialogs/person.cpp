#include "app/dialogs/person.h"

#include "app/ui/dialog.h"

#include <QCoreApplication>
#include <QHBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class PersonDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(PersonDialog)
public:
    // user kosong: kasir baru
    PersonDialog(QWidget *parent, AppContext &context, const std::optional<User> &user)
        : Dialog(parent, user ? tr("Ganti PIN %1").arg(user->name) : tr("Tambah kasir")), m_context(context), m_user(user), m_pin(new PinEdit),
          m_again(new PinEdit)
    {
        if (!user) {
            m_name = new QLineEdit;
            m_name->setObjectName(u"person.name"_s);
            m_name->setMaxLength(longest::kPerson);
            addWidget(new Field(tr("Nama kasir"), m_name));
        } else if (user->role == Role::Owner) {
            m_old = new PinEdit;
            m_old->setObjectName(u"person.oldPin"_s);
            addWidget(new Field(tr("PIN sekarang"), m_old));
        }
        m_pin->setObjectName(u"person.pin"_s);
        m_again->setObjectName(u"person.pin2"_s);
        auto *pins = new QHBoxLayout;
        pins->setSpacing(12);
        pins->addWidget(new Field(tr("PIN baru, 4 sampai 6 angka"), m_pin));
        pins->addWidget(new Field(tr("Ketik sekali lagi"), m_again));
        addLayout(pins);
        addAction(user ? tr("Ganti PIN") : tr("Tambah kasir"));
        (m_name ? m_name : m_old ? static_cast<QLineEdit *>(m_old) : m_pin)->setFocus();
    }

    QString name;

protected:
    void submit() override
    {
        name = m_name ? m_name->text().simplified() : QString();
        if (m_name && name.isEmpty())
            return refuse(errorText({ErrorCode::NameRequired}), m_name);
        if (!isValidPin(m_pin->text()))
            return refuse(errorText({ErrorCode::InvalidPin}), m_pin);
        if (m_pin->text() != m_again->text())
            return refuse(tr("Kedua PIN tidak sama."), m_again);
        auto &auth = m_context.auth();
        if (m_old) {
            if (const auto owner = auth.verifyOwner(m_old->text()); !owner.ok())
                return refuse(errorText(owner.error()), m_old);
        }
        if (m_user) {
            if (const auto done = auth.changePin(m_user->id, m_pin->text(), m_context.actor()); !done.ok())
                return refuse(errorText(done.error()), m_pin);
        } else if (const auto added = auth.addCashier(name, m_pin->text(), m_context.actor()); !added.ok()) {
            return refuse(errorText(added.error()), m_name);
        }
        accept();
    }

private:
    void refuse(const QString &why, QLineEdit *where)
    {
        setError(why);
        where->setFocus();
        where->selectAll();
    }

    AppContext &m_context;
    const std::optional<User> m_user;
    QLineEdit *m_name = nullptr;
    PinEdit *m_old = nullptr;
    PinEdit *m_pin;
    PinEdit *m_again;
};

} // namespace

std::optional<QString> addCashierDialog(QWidget *parent, AppContext &context)
{
    PersonDialog dialog(parent, context, {});
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.name;
}

bool changePinDialog(QWidget *parent, AppContext &context, const User &user)
{
    return PersonDialog(parent, context, user).exec() == QDialog::Accepted;
}

} // namespace ks
