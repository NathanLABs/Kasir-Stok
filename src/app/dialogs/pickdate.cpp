#include "app/dialogs/pickdate.h"

#include "app/language.h"
#include "app/ui/dialog.h"
#include "app/ui/theme.h"

#include <QCalendarWidget>
#include <QCoreApplication>
#include <QTextCharFormat>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class DateDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(DateDialog)
public:
    DateDialog(QWidget *parent, const QDate &current, const QDate &latest)
        : Dialog(parent, tr("Pilih tanggal")), calendar(new QCalendarWidget)
    {
        calendar->setObjectName(u"date.calendar"_s);
        calendar->setLocale(QLocale(uiLanguage() == u"en"_s ? QLocale::English : QLocale::Indonesian));
        calendar->setFirstDayOfWeek(Qt::Monday);
        calendar->setVerticalHeaderFormat(QCalendarWidget::NoVerticalHeader);
        calendar->setHorizontalHeaderFormat(QCalendarWidget::ShortDayNames);
        calendar->setMaximumDate(latest);
        calendar->setSelectedDate(current);
        calendar->setMinimumHeight(310);
        QTextCharFormat plain; // hari Sabtu dan Minggu tidak merah: merah berarti batal di aplikasi ini
        plain.setForeground(theme::color(theme::Token::Ink));
        calendar->setWeekdayTextFormat(Qt::Saturday, plain);
        calendar->setWeekdayTextFormat(Qt::Sunday, plain);
        QTextCharFormat names;
        names.setForeground(theme::color(theme::Token::Soft));
        names.setBackground(theme::color(theme::Token::White));
        calendar->setHeaderTextFormat(names);
        addWidget(calendar);
        addAction(tr("Tampilkan"))->setObjectName(u"date.show"_s);
        connect(calendar, &QCalendarWidget::activated, this, [this] { accept(); });
        calendar->setFocus();
    }

    QCalendarWidget *calendar;
};

} // namespace

std::optional<QDate> askDate(QWidget *parent, const QDate &current, const QDate &latest)
{
    DateDialog dialog(parent, current, latest);
    if (dialog.exec() != QDialog::Accepted)
        return {};
    return dialog.calendar->selectedDate();
}

} // namespace ks
