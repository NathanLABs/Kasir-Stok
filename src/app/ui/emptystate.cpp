#include "app/ui/emptystate.h"

#include "app/ui/controls.h"

#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

EmptyState::EmptyState(QWidget *parent)
    : QWidget(parent), m_title(makeLabel({}, nullptr, this)), m_text(makeLabel({}, "soft", this)),
      m_action(new Button({}, this, Button::Kind::Main))
{
    m_title->setStyleSheet(u"font-size: 18px; font-weight: 700"_s);
    m_action->setObjectName(u"empty.action"_s);
    auto *layout = new QVBoxLayout(this);
    layout->addStretch();
    for (auto *label : {m_title, m_text}) {
        label->setWordWrap(true);
        label->setAlignment(Qt::AlignCenter);
        layout->addWidget(label);
    }
    layout->addSpacing(8);
    layout->addWidget(m_action, 0, Qt::AlignHCenter);
    layout->addStretch();
    connect(m_action, &QPushButton::clicked, this, &EmptyState::actionClicked);
}

void EmptyState::setContent(const QString &title, const QString &text, const QString &action)
{
    m_title->setText(title);
    m_text->setText(text);
    m_action->setLabel(action);
    m_action->setVisible(!action.isEmpty());
}

} // namespace ks
