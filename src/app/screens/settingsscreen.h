#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QStackedWidget;

namespace ks {

class Button;
class SettingsPage;

// Daftar bagian di kiri dan isinya di kanan. Hanya untuk Pemilik.
class SettingsScreen : public Screen
{
    Q_OBJECT
public:
    explicit SettingsScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override;
    void retranslate() override;
    bool isDirty() const override;
    bool canLeave() override;

signals:
    void shopChanged();
    void restored();

private:
    void open(int index);
    SettingsPage *current() const;

    QList<SettingsPage *> m_pages;
    QList<Button *> m_nav;
    QStackedWidget *m_stack;
};

} // namespace ks
