#include "app/ui/welcome.h"

#include "app/credits.h"
#include "app/ui/controls.h"
#include "app/ui/theme.h"

#include <QApplication>
#include <QEvent>
#include <QPainter>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

Welcome::Welcome(QWidget *window) : QWidget(window)
{
    setGeometry(window->rect());
    const auto line = [this](const QString &text, int pixels, int weight) {
        auto *label = makeLabel(text, nullptr, this);
        label->setAlignment(Qt::AlignCenter);
        label->setStyleSheet(u"color: white; font-size: %1px; font-weight: %2"_s.arg(pixels).arg(weight));
        return label;
    };
    auto *layout = new QVBoxLayout(this);
    layout->setContentsMargins(40, 40, 40, 44);
    layout->setSpacing(6);
    layout->addStretch();
    layout->addWidget(line(u"Kasir Stok"_s, 64, 800));
    layout->addWidget(line(freeText(), 28, 700));
    layout->addStretch();
    layout->addWidget(line(copyrightText(), 17, 700));
    layout->addWidget(line(madeByText(), 17, 500));

    m_timer.setSingleShot(true);
    m_timer.setInterval(kShowMs);
    connect(&m_timer, &QTimer::timeout, this, &QWidget::hide);
    window->installEventFilter(this);
    qApp->installEventFilter(this);
}

void Welcome::setDuration(int ms)
{
    m_timer.start(ms);
}

void Welcome::showEvent(QShowEvent *event)
{
    m_timer.start(); // dihitung sejak benar-benar terlihat, bukan sejak dibuat
    raise();
    QWidget::showEvent(event);
}

void Welcome::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.setRenderHint(QPainter::Antialiasing);
    p.drawTiledPixmap(rect(), theme::blirik(devicePixelRatioF()));
    // Tulisannya duduk di atas hijau polos, supaya bintik enamelnya tidak mengganggu.
    p.setPen(Qt::NoPen);
    p.setBrush(theme::color(theme::Token::Green));
    for (const auto *label : findChildren<QLabel *>()) {
        const QSize text = label->sizeHint();
        p.drawRoundedRect(QRect(label->geometry().center() - QPoint(text.width() / 2, text.height() / 2), text).adjusted(-16, -4, 16, 4), 14, 14);
    }
}

void Welcome::mousePressEvent(QMouseEvent *)
{
    hide();
}

bool Welcome::eventFilter(QObject *object, QEvent *event)
{
    if (object == parentWidget() && event->type() == QEvent::Resize)
        setGeometry(parentWidget()->rect());
    else if (event->type() == QEvent::KeyPress && isVisible())
        hide(); // tidak ditahan: ketikan pertama tetap masuk ke layarnya
    return QWidget::eventFilter(object, event);
}

} // namespace ks
