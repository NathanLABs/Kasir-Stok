#include "app/dialogs/exportas.h"

#include "app/ui/dialog.h"
#include "app/ui/theme.h"

#include <QCoreApplication>
#include <QKeyEvent>
#include <QPainter>
#include <QVBoxLayout>

using namespace Qt::StringLiterals;

namespace ks {

namespace {

class FormatButton : public QPushButton
{
public:
    FormatButton(const QString &title, const QString &description) : m_title(title), m_description(description)
    {
        setFixedHeight(50);
        setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        setCursor(Qt::PointingHandCursor);
        setAccessibleName(title + u", "_s + description);
    }

protected:
    void paintEvent(QPaintEvent *) override
    {
        QPainter p(this);
        p.setRenderHint(QPainter::Antialiasing);
        p.setPen(Qt::NoPen);
        p.setBrush(theme::color(isDown() || underMouse() ? theme::Token::Hover : theme::Token::Background));
        p.drawRoundedRect(rect(), 14, 14);
        const auto inside = rect().adjusted(18, 0, -18, 0);
        p.setPen(theme::color(theme::Token::Ink));
        p.setFont(theme::font(16, 700));
        p.drawText(inside, Qt::AlignLeft | Qt::AlignVCenter, m_title);
        p.setPen(theme::color(isDown() || underMouse() ? theme::Token::Ink : theme::Token::Soft));
        p.setFont(theme::font(14, 400));
        p.drawText(inside, Qt::AlignRight | Qt::AlignVCenter, m_description);
    }
    void keyPressEvent(QKeyEvent *event) override
    {
        if (event->key() == Qt::Key_Return || event->key() == Qt::Key_Enter)
            click();
        else
            QPushButton::keyPressEvent(event);
    }

private:
    const QString m_title, m_description;
};

class ExportDialog : public Dialog
{
    Q_DECLARE_TR_FUNCTIONS(ExportDialog)
public:
    ExportDialog(QWidget *parent, const QString &title, const QStringList &tableNames, bool google) : Dialog(parent, title)
    {
        const std::tuple<FileFormat, const char *, QString, QString> choices[] = {
            {FileFormat::Pdf, "export.pdf", u"PDF"_s, tr("Untuk dicetak atau dikirim")},
            {FileFormat::Xlsx, "export.xlsx", u"Excel (.xlsx)"_s, tr("Untuk diolah lagi")},
            {FileFormat::Csv, "export.csv", u"CSV"_s, tr("Untuk program lain")},
            {FileFormat::Ods, "export.ods", u"OpenDocument (.ods)"_s, tr("Untuk LibreOffice")},
            {FileFormat::Html, "export.html", u"HTML"_s, tr("Dibuka di browser")}};
        auto *list = new QVBoxLayout;
        list->setSpacing(8);
        for (const auto &[format, name, label, description] : choices) {
            auto *button = new FormatButton(label, description);
            button->setObjectName(QString::fromLatin1(name));
            list->addWidget(button);
            connect(button, &QPushButton::clicked, this, [this, format] {
                chosen = ExportChoice{format, m_table ? m_table->currentIndex() : 0};
                accept();
            });
        }
        if (google) {
            auto *button = new FormatButton(u"Google Sheets"_s, tr("Bisa dibuka dari HP"));
            button->setObjectName(u"export.google"_s);
            list->addWidget(button);
            connect(button, &QPushButton::clicked, this, [this] {
                chosen = ExportChoice{.google = true};
                accept();
            });
        }
        addLayout(list);
        if (tableNames.size() > 1) {
            m_table = new ComboBox;
            m_table->setObjectName(u"export.table"_s);
            m_table->addItems(tableNames);
            m_table->setCurrentIndex(int(tableNames.size()) - 1);
            addWidget(new Field(tr("CSV cuma muat satu tabel. Isinya:"), m_table));
        }
        findChild<QPushButton *>(u"export.pdf"_s)->setFocus();
    }

    std::optional<ExportChoice> chosen;

private:
    QComboBox *m_table = nullptr;
};

} // namespace

std::optional<ExportChoice> askExport(QWidget *parent, const QString &title, const QStringList &tableNames, bool google)
{
    ExportDialog dialog(parent, title, tableNames, google);
    dialog.exec();
    return dialog.chosen;
}

} // namespace ks
