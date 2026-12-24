#include "app/dialogs/ownerpin.h"

#include "app/ui/dialog.h"

#include <QCoreApplication>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class OwnerPinDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(OwnerPinDialog)
public:
    OwnerPinDialog(QWidget *parent, AuthService &auth, const QString &title, const QString &why)
        : Dialog(parent, title), m_auth(auth), m_pin(new PinEdit)
    {
        addText(why);
        m_pin->setObjectName(u"owner.pin"_s);
        m_pin->setProperty("size", "large");
        addWidget(new Field(tr("PIN Pemilik"), m_pin));
        addAction(tr("Izinkan"));
        m_pin->setFocus();
    }

    std::optional<User> owner;

protected:
    void submit() override
    {
        const auto checked = m_auth.verifyOwner(m_pin->text());
        if (!checked.ok()) {
            setError(errorText(checked.error()));
            m_pin->selectAll();
            m_pin->setFocus();
            return;
        }
        owner = checked.value();
        accept();
    }

private:
    AuthService &m_auth;
    PinEdit *m_pin;
};

} // namespace

std::optional<User> askOwner(QWidget *parent, AuthService &auth, const QString &title, const QString &why)
{
    OwnerPinDialog dialog(parent, auth, title, why);
    dialog.exec();
    return dialog.owner;
}

} // namespace ks
