#include "app/screens/login.h"

#include "app/credits.h"
#include "app/language.h"
#include "app/ui/controls.h"
#include "app/ui/dialog.h"
#include "app/ui/enamelpanel.h"
#include "app/ui/flowlayout.h"
#include "app/ui/pinpad.h"
#include "app/ui/recoverycode.h"
#include "app/ui/theme.h"

#include <QHBoxLayout>
#include <QScrollArea>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

constexpr int kSheet = 520;
constexpr int kSide = 56;

class ForgotDialog : public Dialog
{
public:
    ForgotDialog(QWidget *parent, AuthService &auth)
        : Dialog(parent, LoginScreen::tr("Buat PIN Pemilik baru")), m_auth(auth), m_code(new QLineEdit), m_pin(new PinEdit),
          m_again(new PinEdit)
    {
        addText(LoginScreen::tr("Masukkan kode pemulihan yang kamu catat saat pengaturan awal."));
        m_code->setObjectName(u"forgot.code"_s);
        m_pin->setObjectName(u"forgot.pin"_s);
        m_again->setObjectName(u"forgot.pinAgain"_s);
        addWidget(new Field(LoginScreen::tr("Kode pemulihan"), m_code));
        addWidget(new Field(LoginScreen::tr("PIN baru, 4 sampai 6 angka"), m_pin));
        addWidget(new Field(LoginScreen::tr("Ulangi PIN baru"), m_again));
        addAction(LoginScreen::tr("Simpan PIN baru"));
        m_code->setFocus();
    }

protected:
    void submit() override
    {
        if (m_pin->text() != m_again->text()) {
            setError(LoginScreen::tr("Kedua PIN belum sama."));
            return;
        }
        const auto renewed = m_auth.resetOwnerPin(m_code->text(), m_pin->text());
        if (!renewed.ok()) {
            setError(errorText(renewed.error()));
            return;
        }
        setError({});
        showNewRecoveryCode(this, renewed.value());
        accept();
    }

private:
    AuthService &m_auth;
    QLineEdit *m_code;
    QLineEdit *m_pin;
    QLineEdit *m_again;
};

} // namespace

LoginScreen::LoginScreen(AppContext &context, QWidget *parent)
    : Screen(parent), m_context(context), m_panel(new EnamelPanel(this)), m_users(new QWidget), m_people(makeScroll(m_users)),
      m_pad(new PinPad(this)), m_message(makeLabel({}, "error", this))
{
    auto *sheet = makePanel("sheet", this);
    sheet->setFixedWidth(kSheet);
    auto *column = m_column = new QVBoxLayout(sheet);
    auto *heading = makeLabel({}, nullptr, sheet);
    heading->setStyleSheet(u"font-size: 30px; font-weight: 800"_s);
    column->addWidget(heading);
    new FlowLayout(m_users, 10);
    column->addWidget(m_people);
    column->addSpacing(8);
    column->addWidget(m_pad, 0, Qt::AlignHCenter);
    m_message->setObjectName(u"login.message"_s);
    m_message->setAlignment(Qt::AlignHCenter);
    m_message->setWordWrap(true);
    m_message->setMinimumHeight(40);
    column->addWidget(m_message);
    column->addStretch();
    auto *forgotButton = new Button({}, sheet, Button::Kind::Link);
    forgotButton->setObjectName(u"login.forgot"_s);
    column->addWidget(forgotButton, 0, Qt::AlignHCenter);

    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addStretch(1);
    layout->addWidget(sheet);
    m_panel->lower();

    connect(m_pad, &PinPad::submitted, this, &LoginScreen::tryPin);
    connect(m_pad, &PinPad::edited, this, [this] { m_message->clear(); });
    connect(m_pad, &PinPad::scanned, this, [this] { m_message->setText(tr("Masukkan PIN dulu sebelum scan barang.")); });
    connect(forgotButton, &QPushButton::clicked, this, &LoginScreen::forgot);
    connect(&m_tick, &QTimer::timeout, this, &LoginScreen::updateLock);
    m_tick.setInterval(500);
    live([=, this] {
        heading->setText(tr("Siapa yang bertugas?"));
        forgotButton->setLabel(tr("Lupa PIN Pemilik"));
        m_pad->retranslate();
    });
}

void LoginScreen::resizeEvent(QResizeEvent *event)
{
    m_panel->setGeometry(0, 0, width() - 480, height()); // sampai ke bawah sudut bulat lembar putih
    Screen::resizeEvent(event);
    fitPeople();
}

// Papan PIN selalu utuh. Kalau tidak muat, jaraknya dirapatkan dulu, lalu deretan namanya yang digulir.
void LoginScreen::fitPeople()
{
    const int wanted = m_users->layout()->heightForWidth(kSheet - 2 * kSide);
    int rest = 0;
    m_people->setFixedHeight(0);
    for (const bool tight : {false, true}) {
        m_column->setContentsMargins(kSide, tight ? 24 : 48, kSide, tight ? 16 : 32);
        m_column->setSpacing(tight ? 10 : 18);
        rest = height() - m_column->minimumSize().height();
        if (rest >= wanted)
            break;
    }
    m_people->setFixedHeight(qBound(0, wanted, rest));
}

void LoginScreen::refresh()
{
    const auto old = m_selected;
    m_selected = 0;
    for (const auto &[user, button] : std::exchange(m_buttons, {}))
        delete button;
    for (const auto &user : m_context.auth().users()) {
        auto *button = new Button(user.role == Role::Owner ? tr("%1, Pemilik").arg(user.name) : user.name, m_users, Button::Kind::Chip);
        button->setObjectName(u"login.user.%1"_s.arg(user.id));
        button->setChipColor(theme::color(theme::Token::Background));
        connect(button, &QPushButton::clicked, this, [this, id = user.id] { select(id); });
        m_users->layout()->addWidget(button);
        button->show();
        m_buttons << std::pair(user, button);
    }
    m_panel->setTitle(m_context.settings().shop().name, uiDate(m_context.clock().now().date()));
    m_panel->setCredit(freeText() + u'\n' + copyrightText());
    fitPeople();
    const bool stillThere = std::any_of(m_buttons.begin(), m_buttons.end(), [&](const auto &b) { return b.first.id == old; });
    if (!m_buttons.isEmpty())
        select(stillThere ? old : m_buttons.first().first.id);
}

void LoginScreen::retranslate()
{
    Screen::retranslate();
    if (!m_buttons.isEmpty())
        refresh();
}

void LoginScreen::select(qint64 id)
{
    m_selected = id;
    for (const auto &[user, button] : m_buttons) {
        button->setChecked(user.id == id);
        if (user.id == id)
            m_people->ensureWidgetVisible(button, 0, 0);
    }
    m_pad->clear();
    m_message->clear();
    updateLock();
    m_pad->setFocus();
}

void LoginScreen::updateLock()
{
    const int wait = m_context.auth().lockedSeconds(m_selected);
    const bool wasLocked = !m_pad->isEnabled();
    m_pad->setEnabled(wait == 0);
    if (wait > 0) {
        if (!wasLocked)
            setFocus(); // bukan ke tombol berikutnya, supaya Enter tidak membuka Lupa PIN
        m_message->setText(errorText({ErrorCode::PinLocked, {waitText(wait)}}));
        m_tick.start();
    } else {
        m_tick.stop();
        if (wasLocked) {
            m_message->clear();
            m_pad->setFocus();
        }
    }
}

void LoginScreen::tryPin(const QString &pin)
{
    const auto user = m_context.auth().login(m_selected, pin);
    if (user.ok()) {
        m_message->clear();
        emit loggedIn(user.value());
        return;
    }
    m_message->setText(errorText(user.error()));
    updateLock();
}

void LoginScreen::forgot()
{
    ForgotDialog(this, m_context.auth()).exec();
    updateLock();
    m_pad->setFocus();
}

} // namespace ks
