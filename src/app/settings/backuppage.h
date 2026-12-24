#pragma once

#include "app/settings/page.h"

class QFrame;
class QLabel;

namespace ks {

class Button;

// Keadaan cadangan, folder tambahan, dan pemulihan.
class BackupPage : public SettingsPage
{
    Q_OBJECT
public:
    explicit BackupPage(AppContext &context);

    QString title() const override { return tr("Cadangan"); }
    void refresh() override;
    void retranslate() override;

    // Dialog Windows, bisa diganti oleh tes.
    void setFolderChooser(std::function<QString()> chooser) { m_chooseFolder = std::move(chooser); }
    void setFileChooser(std::function<QString()> chooser) { m_chooseFile = std::move(chooser); }

private:
    void backUpNow();
    void copyTo();
    void pickFolder();
    void dropFolder();
    void restore();

    std::function<QString()> m_chooseFolder;
    std::function<QString()> m_chooseFile;
    bool m_asked = false; // cadangan yang sedang berjalan diminta lewat tombol
    QLabel *m_status;
    QLabel *m_where;
    QFrame *m_problemBox;
    QLabel *m_problem;
    Button *m_now;
    Button *m_copy;
    QLabel *m_extra;
    Button *m_noFolder;
};

} // namespace ks
