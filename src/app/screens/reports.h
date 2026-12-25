#pragma once

#include "app/appcontext.h"
#include "app/ui/screen.h"

class QLabel;
class QScrollArea;
class QStackedWidget;

namespace ks {

class BarChart;
class Button;
class DataTable;
class EmptyState;
class ExportButton;
class FitLabel;
class MethodBar;
class Segmented;

class ReportsScreen : public Screen
{
    Q_OBJECT
public:
    explicit ReportsScreen(AppContext &context, QWidget *parent = nullptr);

    void refresh() override;
    void retranslate() override;

private:
    enum class Preset { Today, Week, Month30, ThisMonth, Picked };
    struct Figure
    {
        QLabel *name;
        FitLabel *value;
        QLabel *note;
    };
    struct Method
    {
        QLabel *name;
        FitLabel *amount;
        QLabel *share;
    };

    QWidget *buildChart();
    QWidget *buildMethods();
    QWidget *buildTop();
    DateRange rangeOf(Preset preset) const;
    void choose(Preset preset);
    void pickRange();
    void fill();
    void fillPoints();
    void fillMethods(Rupiah revenue);
    void fillTop();

    AppContext &m_context;
    Preset m_preset = Preset::Week;
    DateRange m_picked;
    DateRange m_range;

    QList<std::pair<Preset, Button *>> m_presets;
    ExportButton *m_export;
    std::array<Figure, 4> m_figures;
    QLabel *m_chartTitle;
    Segmented *m_view;
    QStackedWidget *m_pages;
    BarChart *m_chart;
    DataTable *m_table;
    EmptyState *m_nothing;
    QLabel *m_methodsTitle;
    MethodBar *m_methodBar;
    std::array<Method, 4> m_methods;
    QLabel *m_topTitle;
    QLabel *m_topNote;
    QScrollArea *m_top;
};

} // namespace ks
