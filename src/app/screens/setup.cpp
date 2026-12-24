#include "app/screens/setup.h"

#include "app/credits.h"
#include "app/dialogs/restorebackup.h"

#include "app/images.h"
#include "app/language.h"
#include "app/ui/controls.h"
#include "app/ui/enamelpanel.h"
#include "app/ui/imagepicker.h"
#include "app/ui/recoverycode.h"
#include "app/ui/secondclick.h"
#include "app/ui/theme.h"

#include <QApplication>
#include <QComboBox>
#include <QFileDialog>
#include <QHBoxLayout>
#include <QPrinterInfo>
#include <QStackedWidget>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

QLineEdit *edit(const Field *field)
{
    return field->findChild<QLineEdit *>();
}

Field *textField(const QString &name, int longest)
{
    auto *editor = new QLineEdit;
    editor->setObjectName(name);
    editor->setMaxLength(longest);
    return new Field({}, editor);
}

Field *pinField(const QString &name)
{
    auto *editor = new PinEdit;
    editor->setObjectName(name);
    return new Field({}, editor);
}

} // namespace

SetupScreen::SetupScreen(AppContext &context, QWidget *parent)
    : Screen(parent), m_context(context), m_code(AuthService::newRecoveryCode()), m_panel(new EnamelPanel(this)),
      m_pages(new QStackedWidget(this)), m_back(new Button({}, this)),
      m_skip(new Button({}, this)), m_next(new Button({}, this, Button::Kind::Main)),
      m_problem(makeLabel({}, "error", this))
{
    m_panel->setGeometry(0, 0, 370, height());
    m_panel->lower();
    m_back->setObjectName(u"setup.back"_s);
    m_skip->setObjectName(u"setup.skip"_s);
    m_next->setObjectName(u"setup.next"_s);
    for (auto *button : {m_back, m_skip, m_next}) {
        button->setFixedHeight(50);
        button->setMinimumWidth(130);
    }
    m_problem->setWordWrap(true);

    auto *bar = new QHBoxLayout;
    bar->setSpacing(10);
    bar->addWidget(m_back);
    bar->addStretch();
    bar->addWidget(m_skip);
    bar->addWidget(m_next);
    auto *column = new QVBoxLayout;
    column->setContentsMargins(56, 48, 56, 40);
    column->setSpacing(16);
    column->addWidget(m_pages, 1);
    column->addWidget(m_problem);
    column->addLayout(bar);
    auto *holder = new QWidget(this);
    holder->setLayout(column);
    holder->setMaximumWidth(760);
    auto *sheet = makePanel("sheet", this);
    auto *inside = new QHBoxLayout(sheet);
    inside->setContentsMargins(0, 0, 0, 0);
    inside->addWidget(holder, 1);
    inside->addStretch();
    // Panel hijau melebar ke bawah lembar putih, supaya sudut bulatnya bersih.
    auto *layout = new QHBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(0);
    layout->addSpacing(330);
    layout->addWidget(sheet, 1);

    // 1. Bahasa. Kedua judulnya sengaja tidak diterjemahkan.
    auto *page = addPage([] { return u"Pilih bahasa / Choose a language"_s; }, {});
    for (const auto &[code, name] : {std::pair{u"id"_s, u"Bahasa Indonesia"_s}, std::pair{u"en"_s, u"English"_s}}) {
        auto *choice = new ChoiceButton(name, {}, this);
        choice->setObjectName(u"setup.language."_s + code);
        connect(choice, &QPushButton::clicked, this, [this, code] {
            if (auto *language = LanguageManager::instance())
                language->set(code);
            go(Start);
        });
        page->addWidget(choice);
    }
    page->addStretch();

    // 2. Toko baru atau pulihkan
    page = addPage([this] { return tr("Mulai dari mana?"); }, {});
    auto *fresh = new ChoiceButton({}, {}, this);
    fresh->setObjectName(u"setup.new"_s);
    connect(fresh, &QPushButton::clicked, this, [this] { go(Shop); });
    auto *restore = new ChoiceButton({}, {}, this);
    restore->setObjectName(u"setup.restore"_s);
    connect(restore, &QPushButton::clicked, this, [this] { go(Restore); });
    live([=] {
        fresh->setTexts(tr("Toko baru"), tr("Mulai dari awal dan isi barangnya sendiri."));
        restore->setTexts(tr("Pulihkan dari cadangan"), tr("Lanjutkan data dari komputer lama atau flashdisk."));
    });
    page->addWidget(fresh);
    page->addWidget(restore);
    page->addStretch();

    // Pulihkan
    page = addPage([this] { return tr("Pulihkan dari cadangan"); },
                   [this] { return tr("Pilih file cadangan Kasir Stok, misalnya dari flashdisk."); });
    auto *browse = new Button({}, this);
    connect(browse, &QPushButton::clicked, this, [this] {
        const auto file = QFileDialog::getOpenFileName(this, tr("Pilih file cadangan"), m_context.backup().folder(), u"Kasir Stok (*.db)"_s);
        if (!file.isEmpty())
            chooseBackup(file);
    });
    live([=] { browse->setLabel(tr("Pilih file cadangan")); });
    m_summary = makeLabel({}, nullptr, this);
    m_summary->setWordWrap(true);
    page->addWidget(browse, 0, Qt::AlignLeft);
    page->addWidget(m_summary);
    page->addStretch();

    // 3. Info toko
    page = addPage([this] { return tr("Info toko"); }, [this] { return tr("Tampil di bagian atas struk. Bisa diubah nanti."); });
    m_shopName = textField(u"setup.shopName"_s, longest::kShopName);
    m_address = textField(u"setup.address"_s, longest::kAddress);
    m_phone = textField(u"setup.phone"_s, longest::kPhone);
    m_logo = new ImagePicker({}, this);
    m_logo->setObjectName(u"setup.logo"_s);
    live([this] {
        m_shopName->setLabel(tr("Nama toko"));
        m_address->setLabel(tr("Alamat (boleh kosong)"));
        m_phone->setLabel(tr("Telepon (boleh kosong)"));
        m_logo->setTitle(tr("Logo di struk (boleh kosong)"));
        m_logo->retranslate();
    });
    for (QWidget *w : std::initializer_list<QWidget *>{m_shopName, m_address, m_phone, m_logo})
        page->addWidget(w);
    page->addStretch();

    // 4. Pemilik
    page = addPage([this] { return tr("PIN Pemilik"); },
                   [this] { return tr("Pemilik bisa mengubah barang, stok, dan pengaturan, serta membatalkan transaksi."); });
    m_ownerName = textField(u"setup.ownerName"_s, longest::kPerson);
    m_pin = pinField(u"setup.pin"_s);
    m_pinAgain = pinField(u"setup.pinAgain"_s);
    live([this] {
        m_ownerName->setLabel(tr("Nama pemilik"));
        m_pin->setLabel(tr("PIN, 4 sampai 6 angka"));
        m_pinAgain->setLabel(tr("Ulangi PIN"));
    });
    for (auto *w : {m_ownerName, m_pin, m_pinAgain})
        page->addWidget(w);
    page->addStretch();

    page = addPage([this] { return tr("Kode pemulihan"); }, {});
    m_codeView = new RecoveryCode(u"setup.code"_s, u"setup.codeNoted"_s, this);
    m_codeView->setCode(m_code);
    connect(m_codeView, &RecoveryCode::notedChanged, m_next, &QWidget::setEnabled);
    live([this] { m_codeView->retranslate(); });
    page->addWidget(m_codeView);
    page->addStretch();

    // 5. Kasir pertama
    page = addPage([this] { return tr("Kasir pertama"); },
                   [this] { return tr("Kasir hanya bisa berjualan. Kalau kamu berjualan sendiri, lewati saja."); });
    m_cashierName = textField(u"setup.cashierName"_s, longest::kPerson);
    m_cashierPin = pinField(u"setup.cashierPin"_s);
    live([this] {
        m_cashierName->setLabel(tr("Nama kasir"));
        m_cashierPin->setLabel(tr("PIN, 4 sampai 6 angka"));
    });
    page->addWidget(m_cashierName);
    page->addWidget(m_cashierPin);
    page->addStretch();

    // 6. Printer dan QRIS
    page = addPage([this] { return tr("Printer dan QRIS"); }, [this] { return tr("Semuanya bisa diisi nanti lewat Pengaturan."); });
    m_printer = new QComboBox;
    m_printer->setObjectName(u"setup.printer"_s);
    m_printer->addItem({}, QString());
    for (const auto &name : QPrinterInfo::availablePrinterNames())
        m_printer->addItem(name, name);
    auto *printerField = new Field({}, m_printer);
    m_paper = new Segmented;
    m_paper->setObjectName(u"setup.paper"_s);
    m_paper->setOptions({u"58 mm"_s, u"80 mm"_s});
    m_paper->setMaximumWidth(260);
    auto *paperField = new Field({}, m_paper);
    m_qris = new ImagePicker({}, this);
    m_qris->setObjectName(u"setup.qris"_s);
    live([=, this] {
        m_printer->setItemText(0, tr("Belum ada printer"));
        printerField->setLabel(tr("Printer struk"));
        paperField->setLabel(tr("Lebar kertas"));
        m_qris->setTitle(tr("Gambar QRIS toko (boleh kosong)"));
        m_qris->retranslate();
    });
    page->addWidget(printerField);
    page->addWidget(paperField);
    page->addWidget(m_qris);
    page->addStretch();

    // Gambar yang sudah ditaruh pengguna di folder Preparation langsung ditawarkan.
    for (const auto &[picker, name] : {std::pair{m_logo, u"logo"_s}, std::pair{m_qris, u"qris"_s}}) {
        if (const auto file = preparedImage(name); !file.isEmpty())
            picker->load(file);
    }

    connect(m_next, &QPushButton::clicked, this, &SetupScreen::next);
    connect(m_back, &QPushButton::clicked, this, &SetupScreen::goBack);
    connect(m_skip, &QPushButton::clicked, this, &SetupScreen::skip);
    live([this] {
        m_back->setLabel(tr("Kembali"));
        m_skip->setLabel(tr("Lewati"));
        updateSteps();
    });
    go(Language);
}

QVBoxLayout *SetupScreen::addPage(std::function<QString()> title, std::function<QString()> intro)
{
    auto *page = new QWidget(m_pages);
    auto *layout = new QVBoxLayout(page);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);
    auto *heading = makeLabel({}, nullptr, page);
    heading->setStyleSheet(u"font-size: 30px; font-weight: 800"_s);
    layout->addWidget(heading);
    auto *text = makeLabel({}, "soft", page);
    text->setWordWrap(true);
    text->setVisible(bool(intro));
    layout->addWidget(text);
    live([=] {
        heading->setText(title());
        if (intro)
            text->setText(intro());
    });
    m_pages->addWidget(page);
    return layout;
}

void SetupScreen::retranslate()
{
    Screen::retranslate();
    if (!m_backupFile.isEmpty())
        chooseBackup(m_backupFile);
}

void SetupScreen::resizeEvent(QResizeEvent *event)
{
    m_panel->setGeometry(0, 0, 370, height());
    Screen::resizeEvent(event);
}

void SetupScreen::updateSteps()
{
    static constexpr int position[] = {0, 1, 1, 2, 3, 3, 4, 5};
    m_panel->setTitle(u"Kasir Stok"_s);
    m_panel->setCredit(freeText() + u'\n' + copyrightText());
    m_panel->setSteps({tr("Bahasa"), tr("Mulai"), tr("Info toko"), tr("PIN Pemilik"), tr("Kasir pertama"), tr("Printer dan QRIS")},
                      position[m_step]);
    m_next->setLabel(m_step == Printer ? tr("Selesai") : m_step == Restore ? tr("Pulihkan data ini") : tr("Lanjut"));
}

void SetupScreen::go(Step step)
{
    ignoreSecondClick(); // tombol Lanjut ada di tempat yang sama di setiap langkah
    m_step = step;
    m_problem->clear();
    m_pages->setCurrentIndex(step);
    m_back->setVisible(step != Language);
    m_next->setVisible(step >= Restore);
    m_skip->setVisible(step >= Cashier);
    m_next->setEnabled(step == Restore ? !m_backupFile.isEmpty() : step != Code || m_codeView->noted());
    updateSteps();
    if (const auto *first = m_pages->currentWidget()->findChild<QLineEdit *>())
        const_cast<QLineEdit *>(first)->setFocus();
}

void SetupScreen::goBack()
{
    go(m_step == Shop ? Start : Step(m_step - 1));
}

void SetupScreen::skip()
{
    if (m_step == Printer) {
        finish(false);
        return;
    }
    edit(m_cashierName)->clear();
    edit(m_cashierPin)->clear();
    go(Printer);
}

void SetupScreen::next()
{
    const auto require = [](Field *field, bool good, const QString &problem) {
        field->setError(good ? QString() : problem);
        if (!good)
            edit(field)->setFocus();
        return good;
    };
    const auto name = [&](Field *field) {
        return require(field, !edit(field)->text().simplified().isEmpty(), errorText({ErrorCode::NameRequired}));
    };
    const auto pin = [&](Field *field) { return require(field, isValidPin(edit(field)->text()), errorText({ErrorCode::InvalidPin})); };

    switch (m_step) {
    case Restore:
        restoreNow();
        break;
    case Shop:
        if (name(m_shopName))
            go(Owner);
        break;
    case Owner:
        if (name(m_ownerName) && pin(m_pin)
            && require(m_pinAgain, edit(m_pin)->text() == edit(m_pinAgain)->text(), tr("Kedua PIN belum sama.")))
            go(Code);
        break;
    case Code:
        go(Cashier);
        break;
    case Cashier: {
        const auto cashier = edit(m_cashierName)->text().simplified();
        if (name(m_cashierName)
            && require(m_cashierName, cashier.compare(edit(m_ownerName)->text().simplified(), Qt::CaseInsensitive) != 0,
                       errorText({ErrorCode::NameTaken, {cashier}}))
            && pin(m_cashierPin))
            go(Printer);
        break;
    }
    case Printer:
        finish(true);
        break;
    default:
        break;
    }
}

void SetupScreen::finish(bool withPrinter)
{
    NewShop shop;
    shop.info = {edit(m_shopName)->text().simplified(), edit(m_address)->text().simplified(), edit(m_phone)->text().simplified(),
                 tr("Terima kasih sudah berbelanja")};
    shop.logo = m_logo->image();
    shop.ownerName = edit(m_ownerName)->text();
    shop.ownerPin = edit(m_pin)->text();
    shop.recoveryCode = m_code;
    shop.cashierName = edit(m_cashierName)->text();
    shop.cashierPin = edit(m_cashierPin)->text();
    if (withPrinter) {
        shop.receipt.printerName = m_printer->currentData().toString();
        shop.receipt.paperMm = m_paper->current() == 1 ? 80 : 58;
        shop.qris = m_qris->image();
    }
    shop.language = uiLanguage();
    shop.categories = QStringList{tr("Sembako"), tr("Minuman"), tr("Jajanan"), tr("Kebersihan"), tr("Lainnya", "kategori")};

    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto created = m_context.createShop(shop);
    QApplication::restoreOverrideCursor();
    if (created.ok())
        emit finished(created.value());
    else
        m_problem->setText(errorText(created.error()));
}

void SetupScreen::chooseBackup(const QString &file)
{
    const auto info = m_context.backup().inspect(file);
    m_backupFile = info.ok() ? file : QString();
    m_problem->setText(info.ok() ? QString() : errorText(info.error()));
    m_summary->clear();
    if (info.ok()) {
        m_summary->setText(backupSummary(info.value()) + u"\n\n"_s + tr("PIN yang berlaku nanti adalah PIN di cadangan ini."));
    }
    if (m_step == Restore)
        m_next->setEnabled(info.ok());
}

void SetupScreen::restoreNow()
{
    QApplication::setOverrideCursor(Qt::WaitCursor);
    const auto done = m_context.restore(m_backupFile);
    QApplication::restoreOverrideCursor();
    if (done.ok())
        emit restored();
    else if (!m_context.isOpen())
        closeAfterLostData(this);
    else
        m_problem->setText(errorText(done.error()));
}

} // namespace ks
