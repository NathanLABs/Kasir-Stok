#include "app/ui/busynotice.h"

#include "app/ui/controls.h"
#include "app/ui/theme.h"

#include <QElapsedTimer>
#include <QEventLoop>
#include <QPainter>
#include <QThread>
#include <QVBoxLayout>

namespace ks {

namespace {
constexpr int kShowAfterMs = 300;
constexpr int kLookEveryMs = 10;
}

BusyNotice::BusyNotice(QWidget *window, const QString &title, const QString &text) : QWidget(window)
{
    hide();
    auto *box = makePanel("white", this);
    box->setFixedWidth(420);
    auto *inside = new QVBoxLayout(box);
    inside->setContentsMargins(28, 24, 28, 24);
    inside->setSpacing(6);
    auto *heading = makeLabel(title, "title");
    heading->setWordWrap(true);
    heading->setAlignment(Qt::AlignCenter);
    inside->addWidget(heading);
    if (!text.isEmpty()) {
        auto *more = makeLabel(text);
        more->setWordWrap(true);
        more->setAlignment(Qt::AlignCenter);
        inside->addWidget(more);
    }
    auto *layout = new QVBoxLayout(this);
    layout->addWidget(box, 0, Qt::AlignCenter);
    setAccessibleName(title);
}

void BusyNotice::waitWhile(const std::function<bool()> &busy)
{
    QElapsedTimer since;
    since.start();
    QEventLoop loop;
    while (busy()) {
        if (isHidden() && since.elapsed() >= kShowAfterMs) {
            setGeometry(parentWidget()->rect());
            raise();
            show();
        }
        loop.processEvents(QEventLoop::ExcludeUserInputEvents);
        QThread::msleep(kLookEveryMs);
    }
}

void BusyNotice::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    auto shade = theme::color(theme::Token::Ink);
    shade.setAlphaF(0.55f);
    p.fillRect(rect(), shade);
}

} // namespace ks
