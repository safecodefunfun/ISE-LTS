#pragma once

#include <QWidget>
#include "ReportData.h"

class QTabWidget;
class QPlainTextEdit;
class QComboBox;
class QTableWidget;
class QLabel;
class QVBoxLayout;

class UtilizationChart : public QWidget
{
    Q_OBJECT
public:
    explicit UtilizationChart(QWidget *parent = nullptr);
    void setItems(const QList<Utilization> &items);

protected:
    void paintEvent(QPaintEvent *event) override;
    QSize sizeHint() const override;

private:
    QList<Utilization> m_items;
};

class PathDiagram : public QWidget
{
    Q_OBJECT
public:
    explicit PathDiagram(QWidget *parent = nullptr);
    void setPath(const TimingPath &path);

protected:
    void paintEvent(QPaintEvent *event) override;
    QSize sizeHint() const override;

private:
    TimingPath m_path;
};

class ReportWidget : public QWidget
{
    Q_OBJECT
public:
    explicit ReportWidget(QWidget *parent = nullptr);
    void load(const QString &buildDir, const QString &top);
    void clear();

private:
    QWidget *buildOverviewTab();
    QWidget *buildPathTab();
    void showPath(int index);

    ReportData m_data;
    QTabWidget *m_tabs = nullptr;
    QLabel *m_freqCard = nullptr;
    QLabel *m_periodCard = nullptr;
    QLabel *m_setupCard = nullptr;
    QLabel *m_holdCard = nullptr;
    UtilizationChart *m_chart = nullptr;
    QTableWidget *m_cellTable = nullptr;
    QComboBox *m_pathCombo = nullptr;
    QLabel *m_pathInfo = nullptr;
    PathDiagram *m_diagram = nullptr;
    QTableWidget *m_stageTable = nullptr;
    QPlainTextEdit *m_raw = nullptr;
};