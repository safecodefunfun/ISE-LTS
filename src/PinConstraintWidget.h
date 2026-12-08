#pragma once

#include <QWidget>
#include <QDialog>
#include "BoardPins.h"
#include "ProjectManager.h"
#include "VerilogPorts.h"

class QTableWidget;
class QListWidget;
class QTreeWidget;
class QComboBox;
class QLabel;
class QPushButton;
class QSplitter;
class BoardCanvas;

// 引脚约束可视化工具：板载资源布局图 + 端口分配树 + 约束核对表。
// 选中端口后点击板图资源即分配引脚（总线可整组映射），「生成 UCF」写回文件。
class PinConstraintWidget : public QWidget
{
    Q_OBJECT
public:
    explicit PinConstraintWidget(QWidget *parent = nullptr);
    void refresh(const ProjectData &project);
    void setDark(bool dark);

signals:
    void jumpTo(const QString &file, int line);
    void ucfWritten(const QString &path);
    void constraintFileAdded(const QString &path);

private:
    void rebuild();
    void fillTable();
    void fillPortTree();
    void selectPin(const QString &pin);
    void onBoardPick(const QString &pin);
    void clearSelected();
    void generate();
    QStringList selectedBits() const;

    BoardCanvas *m_canvas = nullptr;
    QTableWidget *m_table = nullptr;
    QListWidget *m_missing = nullptr;
    QTreeWidget *m_portTree = nullptr;
    QLabel *m_summary = nullptr;
    QLabel *m_legend = nullptr;
    QLabel *m_hint = nullptr;
    QPushButton *m_refreshBtn = nullptr;
    QPushButton *m_clearBtn = nullptr;
    QPushButton *m_resetBtn = nullptr;
    QPushButton *m_generateBtn = nullptr;
    QComboBox *m_target = nullptr;
    QSplitter *m_split = nullptr;
    PinAnalysis m_analysis;
    ProjectData m_project;
    QList<UcfLoc> m_working;
    QList<VPort> m_portList;
    QString m_selBase;
    int m_selBit = -2; // -2 未选中；-1 整个端口；>=0 指定位
    bool m_dark = false;
};

// 工具菜单入口承载窗口（非模态，可与编辑器并行操作）
class PinConstraintDialog : public QDialog
{
    Q_OBJECT
public:
    explicit PinConstraintDialog(QWidget *parent = nullptr);
    PinConstraintWidget *widget = nullptr;
};