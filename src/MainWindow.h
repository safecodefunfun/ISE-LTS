#pragma once

#include <QMainWindow>
#include <QHash>
#include "ProjectManager.h"
#include "ToolchainSettings.h"
#include "BuildPipeline.h"
#include "FlashManager.h"
#include "SimManager.h"

class QTreeWidget;
class QTreeWidgetItem;
class QTabWidget;
class QPlainTextEdit;
class QLabel;
class QProgressBar;
class QAction;
class QDockWidget;
class QSpinBox;
class QMenu;
class CodeEditor;
class ReportWidget;
class WaveformWidget;
class PinConstraintWidget;
class PinConstraintDialog;

class MainWindow : public QMainWindow
{
    Q_OBJECT
public:
    explicit MainWindow(QWidget *parent = nullptr);
    bool openProjectFile(const QString &path);

public slots:
    void startBuild(bool force = false);
    void startSimulation();
    void flashBoard();
    void detectBoard();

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
    void flashPlatform();
    void runSimulation();
    void onSimFinished(bool ok, const QString &summary);
    void onWaveformReady(const VcdData &data);
    void editToolchain();
    void showPinTool();
    void refreshProjectTree();
    void appendBuildLog(const QString &line);
    void onBuildStageStarted(int stage, const QString &name);
    void onBuildFinished(bool ok, const QString &summary);
    void onFlashFinished(bool ok, const QString &summary);
    void jumpFromLog();
    void updateWindowTitle();
    void toggleDarkTheme(bool on);

private:
    void setupUi();
    void setupMenus();
    void applyTheme(bool dark);
    void rebuildRecentMenu();
    void recordRecentProject(const QString &path);
    CodeEditor *openFileInEditor(const QString &path);
    void reloadEditorIfUnmodified(const QString &path);
    bool saveFile(CodeEditor *editor);
    bool confirmDiscardUnsaved();
    void loadReport();
    void setBuildActionsEnabled(bool idle);
    void appendFlashLogFile(const QString &line);

    ProjectManager m_projectManager;
    ToolchainConfig m_toolchain;
    BuildPipeline m_pipeline;
    FlashManager m_flash;
    SimManager m_sim;

    QTreeWidget *m_tree = nullptr;
    QDockWidget *m_projectDock = nullptr;
    QDockWidget *m_outputDock = nullptr;
    QTabWidget *m_editorTabs = nullptr;
    QTabWidget *m_bottomTabs = nullptr;
    QPlainTextEdit *m_buildLog = nullptr;
    QPlainTextEdit *m_flashLog = nullptr;
    ReportWidget *m_report = nullptr;
    PinConstraintWidget *m_pins = nullptr;
    PinConstraintDialog *m_pinsDlg = nullptr;
    WaveformWidget *m_waveform = nullptr;
    QPlainTextEdit *m_simLog = nullptr;
    QSpinBox *m_simTimeSpin = nullptr;
    QLabel *m_statusLabel = nullptr;
    QLabel *m_deviceLabel = nullptr;
    QProgressBar *m_progress = nullptr;
    QHash<QString, CodeEditor *> m_openEditors;

    QAction *m_buildAction = nullptr;
    QAction *m_rebuildAction = nullptr;
    QAction *m_stopAction = nullptr;
    QAction *m_flashAction = nullptr;
    QAction *m_flashPlatformAction = nullptr;
    QAction *m_simAction = nullptr;
    QAction *m_saveAction = nullptr;
    QAction *m_saveAllAction = nullptr;
    QMenu *m_recentMenu = nullptr;
    bool m_dark = false;
};