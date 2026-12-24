#include "app/ui/recoverycode.h"

#include "app/ui/dialog.h"
#include "app/ui/theme.h"

#include <QCheckBox>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

RecoveryCode::RecoveryCode(const QString &codeName, const QString &notedName, QWidget *parent)
    : QWidget(parent), m_explain(makeLabel({}, nullptr, this)), m_code(makeLabel({}, nullptr, this)), m_noted(new QCheckBox(this))
{
    m_explain->setWordWrap(true);
    m_code->setObjectName(codeName);
    m_code->setTextInteractionFlags(Qt::TextSelectableByMouse | Qt::TextSelectableByKeyboard);
    m_code->setAlignment(Qt::AlignCenter);
    m_code->setStyleSheet(u"font-size: 30px; font-weight: 800; background: %1; border-radius: 16px; padding: 18px"_s.arg(
        theme::color(theme::Token::Background).name()));
    m_noted->setObjectName(notedName);
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(0, 0, 0, 0);
    layout->setSpacing(14);
    layout->addWidget(m_explain);
    layout->addWidget(m_code);
    layout->addWidget(m_noted);
    connect(m_noted, &QCheckBox::toggled, this, &RecoveryCode::notedChanged);
    retranslate();
}

void RecoveryCode::setCode(const QString &code)
{
    m_code->setText(code);
}

bool RecoveryCode::noted() const
{
    return m_noted->isChecked();
}

void RecoveryCode::retranslate()
{
    m_explain->setText(tr("Tulis kode ini di kertas dan simpan di tempat aman. Kalau PIN Pemilik lupa, hanya kode ini yang bisa membuat "
                          "PIN baru. Kodenya tidak ditampilkan lagi."));
    m_code->setAccessibleName(tr("Kode pemulihan"));
    m_noted->setText(tr("Kode ini sudah saya catat"));
}

namespace {

class CodeDialog : public Dialog
{
public:
    CodeDialog(QWidget *parent, const QString &code) : Dialog(parent, RecoveryCode::tr("Kode pemulihan baru"))
    {
        auto *view = new RecoveryCode(u"recovery.code"_s, u"recovery.noted"_s, this);
        view->setCode(code);
        addWidget(view);
        auto *done = addAction(RecoveryCode::tr("Selesai"));
        done->setEnabled(false);
        back()->hide();
        connect(view, &RecoveryCode::notedChanged, done, &QWidget::setEnabled);
    }

    void reject() override {} // Esc tidak boleh melewati kodenya
};

} // namespace

void showNewRecoveryCode(QWidget *parent, const QString &code)
{
    CodeDialog(parent, code).exec();
}

} // namespace ks
