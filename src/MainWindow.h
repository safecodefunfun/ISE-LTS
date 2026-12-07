#pragma once

#include <QMainWindow>
#include <QHash>
#include "ProjectManager.h"
#include "ToolchainSettings.h"
#include "BuildPipeline.h"
#include "FlashManager.h"

class QTreeWidget;
class QTreeWidgetItem;
class QTabWidget;
class QPlainTextEdit;
class QLabel;
class QProgressBar;
class QAction;
class QDockWidget;
class CodeEditor;
class ReportWidget;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    bool openProjectFile(const QString &path);

public slots:
    void startBuild();

protected:
    void closeEvent(QCloseEvent *event) override;
    bool eventFilter(QObject *watched, QEvent *event) override;

private slots:
    void newProject();
    void openProject();
    void saveCurrentFile();
    void saveAllFiles();
    void addSourceFile();
    void addConstraintFile();
    void removeSelectedFile();
    void setTopModule();
    void openTreeItem(QTreeWidgetItem *item, int column);
    void stopBuild();
    void flashBoard();
    void detectBoard();
    void editToolchain();
    void refreshProjectTree();
    void appendBuildLog(const QString &line);
    void onBuildStageStarted(int stage, const QString &name);
    void onBuildFinished(bool ok, const QString &summary);
    void onFlashFinished(bool ok, const QString &summary);
    void jumpFromLog();
    void updateWindowTitle();

private:
    void setupUi();
    void setupMenus();
    CodeEditor *openFileInEditor(const QString &path);
    bool saveFile(CodeEditor *editor);
    bool confirmDiscardUnsaved();
    void loadReport();
    void setBuildActionsEnabled(bool idle);

    ProjectManager m_projectManager;
    ToolchainConfig m_toolchain;
    BuildPipeline m_pipeline;
    FlashManager m_flash;

    QTreeWidget *m_tree = nullptr;
    QDockWidget *m_projectDock = nullptr;
    QDockWidget *m_outputDock = nullptr;
    QTabWidget *m_editorTabs = nullptr;
    QTabWidget *m_bottomTabs = nullptr;
    QPlainTextEdit *m_buildLog = nullptr;
    QPlainTextEdit *m_flashLog = nullptr;
    ReportWidget *m_report = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_deviceLabel = nullptr;
    QProgressBar *m_progress = nullptr;
    QHash<QString, CodeEditor *> m_openEditors;

    QAction *m_buildAction = nullptr;
    QAction *m_stopAction = nullptr;
    QAction *m_flashAction = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_saveAllAction = nullptr;
};