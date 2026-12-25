#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QLabel;
class QStackedWidget;

namespace ks {

class Button;
class EmptyState;
class Field;
class MoneyEdit;
class Segmented;
class ShiftSummary;
class TablePanel;

class ShiftScreen : public Screen
{
    Q_OBJECT
public:
    explicit ShiftScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override;
    void retranslate() override;

private:
    QWidget *buildNow();
    QWidget *buildCount();
    QWidget *buildDetails();
    void showNow();
    void showPast(std::optional<qint64> id);
    void showDetails(std::optional<qint64> id);
    QString when(const QDateTime &at) const;
    void openRegister();
    void addCash();
    void check();
    void forgetCount();
    void closeRegister();
    void print(qint64 id);

    AppContext &m_context;
    std::optional<Shift> m_counted; // yang selisihnya sedang tampil
    qint64 m_counter = 0;

    QLabel *m_title;
    Segmented *m_view;
    QStackedWidget *m_left;
    EmptyState *m_closed;
    QLabel *m_opened;
    QLabel *m_movesTitle;
    Button *m_add;
    TablePanel *m_moves;
    TablePanel *m_past;

    QStackedWidget *m_right;
    EmptyState *m_idle;
    QLabel *m_countTitle;
    Field *m_countField;
    MoneyEdit *m_amount;
    Button *m_check;
    QLabel *m_hint;
    ShiftSummary *m_result;
    Field *m_noteField;
    QLineEdit *m_note;
    Button *m_close;

    QLabel *m_pastTitle;
    QLabel *m_pastOpened;
    QLabel *m_pastClosed;
    ShiftSummary *m_pastResult;
    QLabel *m_pastNote;
    Button *m_print;
};

} // namespace ks
