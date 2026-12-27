#include "app/dialogs/google.h"

#include "app/appcontext.h"
#include "app/google/googlesheets.h"
#include "app/ui/dialog.h"
#include "app/ui/secondclick.h"

#include <QApplication>
#include <QElapsedTimer>
#include <QLabel>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

// login dan kirim dalam satu jendela, supaya Pemilik tidak perlu mengulang pilihannya
class GoogleDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(GoogleDialog)
public:
    GoogleDialog(QWidget *parent, AppContext &context) : Dialog(parent, {}), m_google(context.google()), m_text(makeLabel({})), m_note(makeLabel({}, "soft"))
    {
        m_text->setObjectName(u"google.text"_s);
        for (auto *label : {m_text, m_note}) {
            label->setWordWrap(true);
            addWidget(label);
        }
        m_action = addAction({});
        connect(&m_google, &GoogleSheets::changed, this, [this] {
            if (m_step == Step::Browser && m_google.isSignedIn() && !m_google.isSigningIn())
                signedIn();
        });
        connect(&m_google, &GoogleSheets::signInFailed, this, [this](const Error &error) {
            if (m_step == Step::Browser)
                showStep(Step::NotSignedIn, errorText(error));
        });
        connect(&m_google, &GoogleSheets::sent, this, [this](const QUrl &file, const std::optional<Error> &error) {
            if (m_step != Step::Sending)
                return;
            m_file = file;
            showStep(error ? Step::NotSent : Step::Sent, error ? errorText(*error) : QString());
        });
    }

    void startSignIn()
    {
        showStep(Step::Browser);
        m_google.signIn();
    }
    void startSending(const QString &title, const QList<SheetTable> &tables)
    {
        m_title = title;
        m_tables = tables;
        if (m_google.isSignedIn())
            send();
        else
            showStep(Step::Ask);
    }
    void done(int result) override
    {
        if (std::exchange(m_step, Step::Closed) == Step::Browser)
            m_google.cancelSignIn();
        m_google.stopSending();
        Dialog::done(result);
    }

protected:
    void submit() override
    {
        switch (m_step) {
        case Step::Ask:
        case Step::NotSignedIn: startSignIn(); break;
        case Step::Browser:
            if (m_since.elapsed() >= QApplication::doubleClickInterval()) // Enter dua kali cukup satu halaman
                m_google.openBrowserAgain();
            break;
        case Step::NotSent:
            if (m_google.isSignedIn())
                send();
            else
                startSignIn();
            break;
        case Step::Sent:
            m_google.open(m_file);
            accept();
            break;
        case Step::Sending:
        case Step::Closed: break;
        }
    }

private:
    enum class Step { Ask, Browser, NotSignedIn, Sending, NotSent, Sent, Closed };

    void signedIn()
    {
        window()->activateWindow();
        QApplication::alert(parentWidget() ? parentWidget()->window() : this);
        if (m_tables.isEmpty())
            accept();
        else
            send();
    }
    void send()
    {
        showStep(Step::Sending);
        m_google.send(m_title, m_tables);
    }
    void showStep(Step step, const QString &problem = {})
    {
        m_step = step;
        m_since.start();
        ignoreSecondClick(); // tombolnya sama, tapi gunanya sudah berganti
        const auto say = [this](const QString &title, const QString &text, const QString &note, const QString &action, Button::Kind kind = Button::Kind::Main) {
            setTitle(title);
            m_text->setText(text);
            m_note->setText(note);
            m_note->setVisible(!note.isEmpty());
            m_action->setLabel(action);
            m_action->setKind(kind);
            m_action->setVisible(!action.isEmpty());
        };
        back()->setLabel(step == Step::Sent ? tr("Tutup") : tr("Kembali"));
        switch (step) {
        case Step::Ask:
            say(tr("Masuk dengan Google dulu"), tr("Laporannya disimpan di Google Drive-mu. Cukup masuk sekali, sesudah itu tinggal kirim."),
                tr("Kasir Stok hanya bisa membuka file yang dibuatnya sendiri."), tr("Buka browser"));
            break;
        case Step::Browser:
            say(tr("Lanjutkan di browser"), tr("Pilih akun Google-mu, lalu izinkan Kasir Stok."), tr("Kalau halamannya tidak muncul, buka lagi."),
                tr("Buka lagi browsernya"), Button::Kind::Plain);
            break;
        case Step::NotSignedIn: say(tr("Belum masuk ke Google"), problem, {}, tr("Coba lagi")); break;
        case Step::Sending: say(tr("Mengirim ke Google Sheets"), tr("Tunggu sebentar."), {}, {}); break;
        case Step::NotSent: say(tr("Laporannya belum terkirim"), problem, {}, m_google.isSignedIn() ? tr("Coba lagi") : tr("Masuk lagi")); break;
        case Step::Sent:
            say(tr("Laporan terkirim"), m_google.email().isEmpty() ? tr("Filenya ada di Google Drive-mu.") : tr("Filenya ada di Google Drive %1.").arg(m_google.email()), {},
                tr("Buka filenya"));
            break;
        case Step::Closed: break;
        }
        // selagi mengirim, Enter jangan sampai menekan Kembali
        (m_action->isHidden() ? static_cast<QWidget *>(this) : m_action)->setFocus();
    }

    GoogleSheets &m_google;
    QLabel *m_text, *m_note;
    Button *m_action;
    Step m_step = Step::Ask;
    QElapsedTimer m_since;
    QString m_title;
    QList<SheetTable> m_tables;
    QUrl m_file;
};

} // namespace

bool signInToGoogle(QWidget *parent, AppContext &context)
{
    GoogleDialog dialog(parent, context);
    dialog.startSignIn();
    return dialog.exec() == QDialog::Accepted;
}

void sendToGoogle(QWidget *parent, AppContext &context, const QString &title, const QList<SheetTable> &tables)
{
    GoogleDialog dialog(parent, context);
    dialog.startSending(title, tables);
    dialog.exec();
}

} // namespace ks
