#include "app/screens/paymentpanel.h"

#include "app/dialogs/confirm.h"
#include "app/dialogs/ownerpin.h"
#include "app/ui/controls.h"
#include "app/ui/secondclick.h"
#include "app/ui/theme.h"
#include "app/ui/toast.h"
#include "core/pricing.h"

#include <QHBoxLayout>
#include <QKeyEvent>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

using theme::Token;

namespace {
constexpr int kReadChangeMs = 600; // kembalian tidak boleh hilang karena Enter atau klik yang tertekan dua kali
constexpr int kScannerPauseMs = 300; // Enter secepat ini setelah angka berasal dari scanner, bukan dari orang
}

// Gambar yang mengisi ruangnya tanpa berubah bentuk.
class Picture : public QLabel
{
    Q_OBJECT
public:
    explicit Picture(QWidget *parent = nullptr) : QLabel(parent)
    {
        setAlignment(Qt::AlignCenter);
        setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Ignored);
    }

    void setSource(const QByteArray &image)
    {
        m_source = QPixmap();
        m_source.loadFromData(image);
        fit();
    }
    bool isEmpty() const { return m_source.isNull(); }

protected:
    void resizeEvent(QResizeEvent *event) override
    {
        QLabel::resizeEvent(event);
        fit();
    }

private:
    void fit()
    {
        if (m_source.isNull() || size().isEmpty()) {
            setPixmap({});
            return;
        }
        const auto ratio = devicePixelRatioF();
        auto scaled = m_source.scaled((QSizeF(size()) * ratio).toSize(), Qt::KeepAspectRatio, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(ratio);
        setPixmap(scaled);
    }

    QPixmap m_source;
};

PaymentPanel::PaymentPanel(AppContext &context, QWidget *parent)
    : QFrame(parent), m_context(context), m_pages(new QStackedWidget(this))
{
    setProperty("panel", "sheet");
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(22, 18, 22, 20);
    m_pages->addWidget(buildPayPage());
    m_pages->addWidget(buildDonePage());
    layout->addWidget(m_pages);
    retranslate();
}

QWidget *PaymentPanel::buildPayPage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    m_title = makeLabel({}, "title");
    m_back = new Button;
    m_back->setObjectName(u"pay.back"_s);
    m_back->setKeyHint(u"Esc"_s);
    auto *head = new QHBoxLayout;
    head->addWidget(m_title);
    head->addStretch();
    head->addWidget(m_back);
    layout->addLayout(head);

    m_totalLabel = makeLabel({}, "strong");
    m_total = new FitLabel(44, 800);
    m_total->setObjectName(u"pay.total"_s);
    m_total->setAlignment(Qt::AlignRight | Qt::AlignBottom);
    auto *total = new QHBoxLayout;
    total->addWidget(m_totalLabel, 0, Qt::AlignBottom);
    total->addWidget(m_total, 1);
    layout->addLayout(total);

    m_method = new Segmented;
    m_method->setObjectName(u"pay.method"_s);
    layout->addWidget(m_method);

    m_cash = buildCash();
    layout->addWidget(m_cash);
    m_qrisBox = buildQris();
    layout->addWidget(m_qrisBox, 1);

    m_check = makePanel("quiet");
    m_checkTitle = makeLabel({}, "strong");
    m_checkText = makeLabel({});
    m_checkText->setWordWrap(true);
    auto *check = new QVBoxLayout(m_check);
    check->setContentsMargins(18, 14, 18, 14);
    check->setSpacing(2);
    check->addWidget(m_checkTitle);
    check->addWidget(m_checkText);
    layout->addWidget(m_check);
    layout->addStretch();

    m_error = makeLabel({}, "error");
    m_error->setWordWrap(true);
    layout->addWidget(m_error);
    m_finish = new Button({}, nullptr, Button::Kind::Go);
    m_finish->setObjectName(u"pay.finish"_s);
    m_finish->setKeyHint(u"Enter"_s);
    m_finish->installEventFilter(this);
    layout->addWidget(m_finish);

    connect(m_back, &QPushButton::clicked, this, &PaymentPanel::back);
    connect(m_method, &Segmented::changed, this, &PaymentPanel::sync);
    connect(m_method, &Segmented::clicked, this, &PaymentPanel::focusInput); // yang memakai tombol panah tetap di deretannya
    connect(m_received, &QLineEdit::textChanged, this, &PaymentPanel::sync);
    connect(m_received, &QLineEdit::returnPressed, this, &PaymentPanel::finish);
    connect(m_finish, &QPushButton::clicked, this, &PaymentPanel::finish);
    return page;
}

QWidget *PaymentPanel::buildCash()
{
    auto *cash = new QWidget;
    auto *layout = new QVBoxLayout(cash);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(12);

    m_received = new MoneyEdit;
    m_received->setObjectName(u"pay.received"_s);
    m_received->installEventFilter(this);
    m_received->setStyleSheet(u"font-size: 28px; font-weight: 800"_s);
    auto *box = new InputFrame(m_received, InputFrame::Border::Strong);
    box->setFixedHeight(64);
    m_receivedLabel = makeLabel({}, nullptr, box);
    auto *row = new QHBoxLayout(box);
    row->setContentsMargins(18, 0, 18, 0);
    row->addWidget(m_receivedLabel);
    row->addWidget(m_received, 1);
    layout->addWidget(box);

    auto *quick = new QHBoxLayout;
    quick->setSpacing(8);
    for (int i = 0; i < 4; ++i) {
        auto *button = new Button({}, nullptr, Button::Kind::Quick);
        button->setObjectName(u"pay.quick.%1"_s.arg(i));
        button->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        connect(button, &QPushButton::clicked, this, [this, i] {
            if (i == 0)
                m_received->clear(); // kosong berarti uang pas
            else
                m_received->setValue(parseRupiah(m_quick[i]->label()).value_or(0));
            focusInput();
        });
        quick->addWidget(button);
        m_quick << button;
    }
    layout->addLayout(quick);

    m_changeBox = makePanel("good");
    m_changeBox->setMinimumHeight(74);
    m_changeLabel = makeLabel({}, "strong");
    m_changeLabel->setObjectName(u"pay.changeLabel"_s);
    m_change = new FitLabel(40, 800);
    m_change->setObjectName(u"pay.change"_s);
    m_change->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
    auto *change = new QHBoxLayout(m_changeBox);
    change->setContentsMargins(18, 8, 18, 8);
    change->addWidget(m_changeLabel);
    change->addWidget(m_change, 1);
    layout->addWidget(m_changeBox);
    return cash;
}

QWidget *PaymentPanel::buildQris()
{
    auto *box = new QWidget;
    auto *layout = new QVBoxLayout(box);
    layout->setContentsMargins(0, 0, 0, 0);
    m_qris = new Picture;
    m_qris->setObjectName(u"pay.qris"_s);
    m_qris->setMinimumHeight(150);
    layout->addWidget(m_qris, 1);

    m_qrisEmpty = makePanel("quiet");
    m_qrisMissing = makeLabel({});
    m_qrisMissing->setFixedSize(150, 150);
    m_qrisMissing->setAlignment(Qt::AlignCenter);
    m_qrisMissing->setWordWrap(true);
    m_qrisMissing->setStyleSheet(u"background: white; border: 2px dashed %1; border-radius: 14px; padding: 8px; font-size: 14px;"
                                 " font-weight: 600"_s.arg(theme::color(Token::Border).name()));
    m_qrisHelp = makeLabel({});
    m_qrisHelp->setWordWrap(true);
    auto *empty = new QHBoxLayout(m_qrisEmpty);
    empty->setContentsMargins(16, 16, 16, 16);
    empty->setSpacing(18);
    empty->addWidget(m_qrisMissing);
    empty->addWidget(m_qrisHelp, 1);
    layout->addWidget(m_qrisEmpty, 0, Qt::AlignTop);
    return box;
}

QWidget *PaymentPanel::buildDonePage()
{
    auto *page = new QWidget;
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);
    m_doneTitle = makeLabel({}, "title");
    m_doneTitle->setObjectName(u"done.title"_s);
    layout->addWidget(m_doneTitle);

    auto *box = makePanel("good");
    m_doneLabel = makeLabel({}, "heading");
    m_doneChange = new FitLabel(62, 800);
    m_doneChange->setObjectName(u"done.change"_s);
    m_doneText = makeLabel({});
    m_doneText->setStyleSheet(u"font-size: 30px; font-weight: 800"_s);
    m_doneText->setWordWrap(true);
    auto *inside = new QVBoxLayout(box);
    inside->setContentsMargins(22, 22, 22, 22);
    inside->setSpacing(2);
    for (auto *label : {m_doneLabel, m_doneChange, m_doneText})
        inside->addWidget(label);
    layout->addWidget(box);

    m_printBox = makePanel("quiet");
    m_printTitle = makeLabel({}, "strong");
    m_printStatus = makeLabel({});
    m_printStatus->setObjectName(u"done.status"_s);
    m_printStatus->setWordWrap(true);
    auto *print = new QVBoxLayout(m_printBox);
    print->setContentsMargins(18, 14, 18, 14);
    print->setSpacing(2);
    print->addWidget(m_printTitle);
    print->addWidget(m_printStatus);
    layout->addWidget(m_printBox);
    m_reprint = new Button;
    m_reprint->setObjectName(u"done.reprint"_s);
    m_reprint->setFixedHeight(50);
    m_reprint->installEventFilter(this);
    layout->addWidget(m_reprint);
    layout->addStretch();
    connect(m_reprint, &QPushButton::clicked, this, [this] {
        printReceipt();
        ignoreSecondClick(); // klik dua kali bukan dua struk
    });
    connect(&m_context.printer(), &ReceiptPrinter::finished, this, [this](qint64 id, const std::optional<Error> &error) {
        if (id != saleId() || !m_context.isOpen())
            return;
        m_printError = error;
        m_printState = !error ? PrintState::Printed : error->code == ErrorCode::PrinterNotSet ? PrintState::NoPrinter : PrintState::Failed;
        showPrintState();
    });

    m_new = new Button({}, nullptr, Button::Kind::Go);
    m_new->setObjectName(u"done.new"_s);
    m_new->setKeyHint(u"Enter"_s);
    m_new->installEventFilter(this);
    layout->addWidget(m_new);
    connect(m_new, &QPushButton::clicked, this, [this] {
        if (m_doneSince.elapsed() >= kReadChangeMs)
            emit next();
    });
    return page;
}

void PaymentPanel::retranslate()
{
    m_title->setText(tr("Pembayaran"));
    m_back->setLabel(tr("Kembali"));
    m_totalLabel->setText(tr("Total"));
    m_method->setAccessibleName(tr("Cara bayar"));
    m_method->setOptions({tr("Tunai"), tr("QRIS"), tr("Transfer")});
    m_receivedLabel->setText(tr("Uang diterima"));
    m_received->setPlaceholderText(tr("Uang pas"));
    m_received->setAccessibleName(tr("Uang diterima"));
    m_quick[0]->setLabel(tr("Uang pas"));
    m_qrisMissing->setText(tr("Gambar QRIS toko belum diisi"));
    m_qrisHelp->setText(tr("Pemilik mengisi gambarnya sekali lewat Pengaturan. Setelah itu QRIS toko tampil di sini."));
    m_new->setLabel(tr("Transaksi baru"));
    sync();
    if (m_result)
        showDone(*m_result);
}

void PaymentPanel::start(const Cart &cart, Rupiah total)
{
    m_cart = cart;
    m_due = total;
    m_result.reset();
    m_method->setCurrent(int(PayMethod::Cash));
    m_received->clear();
    m_total->setText(formatRupiah(total, true));
    const auto amounts = quickCash(total);
    for (int i = 1; i < m_quick.size(); ++i) {
        const bool used = size_t(i) <= amounts.size();
        m_quick[i]->setVisible(used);
        if (used)
            m_quick[i]->setLabel(formatRupiah(amounts[size_t(i) - 1]));
    }
    m_qris->setSource(m_context.settings().asset(AssetKey::Qris));
    m_qris->setVisible(!m_qris->isEmpty());
    m_qrisEmpty->setVisible(m_qris->isEmpty());
    m_pages->setCurrentIndex(0);
    sync();
    focusInput();
}

bool PaymentPanel::isDone() const
{
    return m_pages->currentIndex() == 1;
}

void PaymentPanel::choose(PayMethod method)
{
    if (isDone() || m_busy)
        return;
    m_method->setCurrent(int(method));
    sync();
    focusInput();
}

void PaymentPanel::scanRefused()
{
    m_stray = false;
    m_typed.invalidate();
}

PayMethod PaymentPanel::method() const
{
    return PayMethod(qMax(0, m_method->current()));
}

void PaymentPanel::sync()
{
    const auto chosen = method();
    const bool cash = chosen == PayMethod::Cash;
    m_cash->setVisible(cash);
    m_qrisBox->setVisible(chosen == PayMethod::Qris);
    m_check->setVisible(!cash);
    m_checkTitle->setText(chosen == PayMethod::Qris ? tr("Cek HP toko dulu") : tr("Cek rekening toko dulu"));
    m_checkText->setText(tr("Tekan tombol di bawah setelah uang %1 benar-benar masuk.").arg(formatRupiah(m_due, true)));

    const Rupiah change = (m_received->isBlank() ? m_due : m_received->value()) - m_due;
    const bool suspicious = looksMistyped(m_due, m_due + change);
    m_changeLabel->setText(change < 0 ? tr("Masih kurang") : suspicious ? tr("Cek lagi angkanya") : tr("Kembalian"));
    m_change->setText(formatRupiah(qAbs(change)));
    setPanel(m_changeBox, change < 0 || suspicious ? "warn" : "good");
    m_error->clear();
    m_error->hide();
    m_finish->setLabel(!cash ? tr("Uang sudah masuk") : willPrint() ? tr("Terima dan cetak struk") : tr("Terima uang"));
    m_finish->setEnabled(!m_busy && (!cash || (change >= 0 && !suspicious)));
}

void PaymentPanel::focusInput()
{
    m_stray = false;
    if (method() == PayMethod::Cash) {
        m_received->setFocus();
        m_received->selectAll(); // angka yang diketik berikutnya langsung menggantikan
    } else {
        m_finish->setFocus();
    }
}

void PaymentPanel::finish()
{
    if (m_busy)
        return;
    if (!m_finish->isEnabled()) {
        if (looksMistyped(m_due, m_received->value()))
            focusInput(); // ketikan berikutnya menggantikan angka yang salah
        return;
    }
    m_busy = true;
    m_finish->setEnabled(false);
    const PaymentInput input{method(), m_received->isBlank() ? m_due : m_received->value()};
    auto &sales = m_context.sales();
    auto saved = sales.finalize(m_cart, input, {m_due}, m_context.actor());
    if (!saved.ok() && saved.error().code == ErrorCode::ClockBehind) {
        const auto title = tr("Jam komputer mundur");
        const auto why = tr("Jam komputer lebih lambat dari transaksi terakhir. Betulkan jam Windows dulu, supaya tanggal di struk dan"
                            " laporan benar. Pemilik bisa tetap menyimpan dengan jam sekarang.");
        std::optional<qint64> approved;
        if (!m_context.isOwner()) {
            if (const auto owner = askOwner(this, m_context.auth(), title, why))
                approved = owner->id;
        } else if (confirm(this, title, why, tr("Tetap simpan"))) {
            approved = m_context.user->id;
        }
        if (approved)
            saved = sales.finalize(m_cart, input, {m_due, true}, m_context.actor(approved));
    }
    m_busy = false;
    if (saved.ok()) {
        const auto settings = m_context.settings().receipt();
        m_context.printer().markUnprinted(saved.value().saleId);
        m_printState = settings.autoPrint && settings.printerName.isEmpty() ? PrintState::NoPrinter : PrintState::NotAsked;
        m_printError.reset();
        showDone(saved.value());
        if (willPrint())
            printReceipt();
        m_doneSince.start();
        m_new->setFocus();
        emit paid(saved.value());
        return;
    }
    sync();
    const auto &error = saved.error();
    if (error.code != ErrorCode::SaveFailed && error.code != ErrorCode::ClockBehind) {
        emit refused(error);
        return;
    }
    m_error->setText(errorText(error));
    m_error->show();
    focusInput();
}

// Kasir bisa lupa bahwa pembayarannya masih terbuka, lalu mengetik nama barang dan Enter seperti biasa. Scanner yang
// terlalu lambat untuk dikenali juga sampai ke sini sebagai ketikan. Enter yang seperti itu bukan persetujuan.
bool PaymentPanel::eventFilter(QObject *object, QEvent *event)
{
    const bool pressed = event->type() == QEvent::KeyPress;
    if ((object == m_finish || object == m_new) && (pressed || event->type() == QEvent::KeyRelease)
        && static_cast<QKeyEvent *>(event)->key() == Qt::Key_Space)
        return true; // spasi di tengah nama barang yang sedang diketik tidak menekan tombolnya; Enter tetap bisa
    if ((object == m_new || object == m_reprint) && pressed) {
        const auto text = static_cast<QKeyEvent *>(event)->text();
        if (text.size() == 1 && text[0].isLetterOrNumber()) { // kasir sudah mengetik barang pembeli berikutnya
            emit typed(text);
            return true;
        }
    }
    if ((object == m_finish || object == m_received) && pressed) {
        const auto *key = static_cast<QKeyEvent *>(event);
        const bool shortcut = key->modifiers() & (Qt::ControlModifier | Qt::AltModifier | Qt::MetaModifier);
        const auto typed = key->text().size() == 1 && !shortcut ? key->text()[0] : QChar();
        if (typed.isLetterOrNumber()) {
            m_stray = typed.isLetter() || object == m_finish; // di isian uang, angka memang ditunggu
            if (m_stray)
                m_typed.start();
            else
                m_typed.invalidate();
        } else if (key->key() == Qt::Key_Return || key->key() == Qt::Key_Enter) {
            if (key->isAutoRepeat())
                return true; // Enter yang masih tertekan bukan persetujuan
            if (m_stray) {
                m_stray = false; // Enter berikutnya disengaja
                m_typed.start();
                toast(this, tr("Pembayarannya belum selesai. Untuk menambah barang, tekan Esc dulu."));
                return true;
            }
            if (m_typed.isValid() && !m_typed.hasExpired(kScannerPauseMs))
                return true; // akhiran kedua dari scanner yang sama
        }
    }
    return QFrame::eventFilter(object, event);
}

void PaymentPanel::showDone(const SaleResult &result)
{
    m_result = result;
    const auto paid = method();
    m_doneTitle->setText(tr("Transaksi %1 tersimpan").arg(receiptNumber(result.number)));
    m_doneLabel->setText(tr("Kembalian"));
    m_doneChange->setText(formatRupiah(result.change, true));
    m_doneText->setText((paid == PayMethod::Qris ? tr("QRIS %1 diterima") : tr("Transfer %1 diterima")).arg(formatRupiah(result.total, true)));
    m_doneLabel->setVisible(paid == PayMethod::Cash);
    m_doneChange->setVisible(paid == PayMethod::Cash);
    m_doneText->setVisible(paid != PayMethod::Cash);
    showPrintState();
    m_pages->setCurrentIndex(1);
}

bool PaymentPanel::willPrint() const
{
    const auto settings = m_context.settings().receipt();
    return settings.autoPrint && !settings.printerName.isEmpty();
}

void PaymentPanel::printReceipt()
{
    auto receipt = m_context.sales().receipt(saleId());
    if (!receipt)
        return;
    receipt->copy = !m_context.printer().isUnprinted(receipt->saleId);
    m_printState = PrintState::Sending;
    showPrintState();
    m_context.printer().print(*receipt, m_context.settings().receipt());
}

void PaymentPanel::showPrintState()
{
    const bool failed = m_printState == PrintState::Failed;
    setPanel(m_printBox, failed ? "warn" : "quiet");
    m_printTitle->setText(tr("Struk belum tercetak"));
    m_printTitle->setVisible(failed);
    m_printBox->setVisible(m_printState != PrintState::NotAsked);
    switch (m_printState) {
    case PrintState::NotAsked:
        break;
    case PrintState::NoPrinter:
        m_printStatus->setText(errorText({ErrorCode::PrinterNotSet}));
        break;
    case PrintState::Sending:
        m_printStatus->setText(tr("Struk sedang dicetak."));
        break;
    case PrintState::Printed:
        m_printStatus->setText(tr("Struk sudah dicetak."));
        break;
    case PrintState::Failed:
        m_printStatus->setText(tr("Transaksinya sudah aman tersimpan.") + u' '
                               + (m_printError->code == ErrorCode::PrintFailed ? tr("Cek kabel dan kertas printer, lalu cetak ulang.")
                                                                             : errorText(*m_printError)));
        break;
    }
    const bool firstTime = m_printState == PrintState::NotAsked;
    m_reprint->setLabel(failed ? tr("Cetak ulang struk") : firstTime ? tr("Cetak struk") : tr("Cetak sekali lagi"));
    m_reprint->setVisible(m_printState != PrintState::NoPrinter && !m_context.settings().receipt().printerName.isEmpty());
    m_reprint->setEnabled(m_printState != PrintState::Sending);
}

} // namespace ks

#include "paymentpanel.moc"
