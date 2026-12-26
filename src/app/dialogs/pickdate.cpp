#include "app/dialogs/pickdate.h"

#include "app/language.h"
#include "app/ui/dialog.h"
#include "app/ui/theme.h"

#include <QCalendarWidget>
#include <QCoreApplication>
#include <QHBoxLayout>
#include <QTextCharFormat>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

QCalendarWidget *makeCalendar(const QString &name, const QDate &current, const QDate &latest)
{
    auto *calendar = new QCalendarWidget;
    calendar->setObjectName(name);
    calendar->setLocale(QLocale(uiLanguage() == u"en"_s ? QLocale::English : QLocale::Indonesian));
    calendar->setFirstDayOfWeek(Qt::Monday);
    calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
    calendar->setHorizontalHeaderFormat(QCalendarWidget::ShortDayNames);
    calendar->setMaximumDate(latest);
    calendar->setSelectedDate(current);
    calendar->setMinimumHeight(310);
    QTextCharFormat plain; // merah hanya untuk yang batal
    plain.setForeground(theme::color(theme::Token::Ink));
    calendar->setWeekdayTextFormat(Qt::Saturday, plain);
    calendar->setWeekdayTextFormat(Qt::Sunday, plain);
    QTextCharFormat names;
    names.setForeground(theme::color(theme::Token::Soft));
    names.setBackground(theme::color(theme::Token::White));
    calendar->setHeaderTextFormat(names);
    return calendar;
}

class DateDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(DateDialog)
public:
    DateDialog(QWidget *parent, const QDate &current, const QDate &latest)
        : Dialog(parent, tr("Pilih tanggal")), calendar(makeCalendar(u"date.calendar"_s, current, latest))
    {
        addWidget(calendar);
        addAction(tr("Tampilkan"))->setObjectName(u"date.show"_s);
        connect(calendar, &QCalendarWidget::activated, this, [this] { accept(); });
        calendar->setFocus();
    }

    QCalendarWidget *calendar;
};

class RangeDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(DateDialog)
public:
    RangeDialog(QWidget *parent, const DateRange &current, const QDate &latest)
        : Dialog(parent, tr("Pilih tanggal")), from(makeCalendar(u"date.from"_s, current.from, latest)), to(makeCalendar(u"date.to"_s, current.to, latest))
    {
        setContentWidth(800);
        auto *both = new QHBoxLayout;
        both->setSpacing(20);
        both->addWidget(new Field(tr("Dari"), from), 1);
        both->addWidget(new Field(tr("Sampai"), to), 1);
        addLayout(both);
        addAction(tr("Tampilkan"))->setObjectName(u"date.show"_s);
        from->setFocus();
    }

    DateRange range() const { return {qMin(from->selectedDate(), to->selectedDate()), qMax(from->selectedDate(), to->selectedDate())}; }

    QCalendarWidget *from;
    QCalendarWidget *to;
};

} // namespace

std::optional<QDate> askDate(QWidget *parent, const QDate &current, const QDate &latest)
{
    DateDialog dialog(parent, current, latest);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.calendar->selectedDate();
}

std::optional<DateRange> askRange(QWidget *parent, const DateRange &current, const QDate &latest)
{
    RangeDialog dialog(parent, current, latest);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.range();
}

} // namespace ks
