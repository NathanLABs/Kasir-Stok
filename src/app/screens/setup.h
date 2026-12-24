#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QCheckBox;
class QComboBox;
class QLabel;
class QLineEdit;
class QStackedWidget;
class QVBoxLayout;

namespace ks {

class Button;
class EnamelPanel;
class Field;
class ImagePicker;
class RecoveryCode;
class Segmented;

// Pengaturan awal. Tidak ada yang disimpan sampai langkah terakhir, lalu semuanya disimpan sekaligus.
class SetupScreen : public Screen
{
    Q_OBJECT
public:
    explicit SetupScreen(AppContext &context, QWidget *parent = nullptr);

    void retranslate() override;
    void chooseBackup(const QString &file); // periksa file cadangan dan tampilkan ringkasannya

signals:
    void finished(const ks::User &owner);
    void restored();

protected:
    void resizeEvent(QResizeEvent *event) override;

private:
    enum Step { Language, Start, Restore, Shop, Owner, Code, Cashier, Printer };

    QVBoxLayout *addPage(std::function<QString()> title, std::function<QString()> intro);
    void go(Step step);
    void next();
    void goBack();
    void skip();
    void finish(bool withPrinter);
    void restoreNow();
    void updateSteps();

    AppContext &m_context;
    Step m_step = Language;
    QString m_code;       // disiapkan sekali, supaya yang dicatat pengguna tidak berubah
    QString m_backupFile; // kosong kalau belum ada yang sah
    EnamelPanel *m_panel;
    QStackedWidget *m_pages;
    Button *m_back;
    Button *m_skip;
    Button *m_next;
    QLabel *m_problem;
    Field *m_shopName, *m_address, *m_phone, *m_ownerName, *m_pin, *m_pinAgain, *m_cashierName, *m_cashierPin;
    ImagePicker *m_logo, *m_qris;
    RecoveryCode *m_codeView;
    QComboBox *m_printer;
    Segmented *m_paper;
    QLabel *m_summary;
};

} // namespace ks
