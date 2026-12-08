#include "MainWindow.h"
#include "CodeEditor.h"
#include "ErrorExplainer.h"
#include "Highlighter.h"
#include "PinConstraintWidget.h"
#include "ReportWidget.h"
#include "WaveformWidget.h"

#include <QApplication>
#include <QCloseEvent>
#include <QComboBox>
#include <QDialog>
#include <QDir>
#include <QFile>
#include <QMouseEvent>
#include <QDialogButtonBox>
#include <QDockWidget>
#include <QFileDialog>
#include <QFileInfo>
#include <QFormLayout>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QIcon>
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QMenu>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QSettings>
#include <QSpinBox>
#include <QStatusBar>
#include <QStyleFactory>
#include <QTabWidget>
#include <QTextBlock>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

// Qt 6.2 compatibility: QMenu::addAction(text, [shortcut,] receiver, slot)
// overloads only exist since Qt 6.3; build the action explicitly instead.
template <typename Ctx, typename Func>
static QAction *act(QMenu *menu, const QString &text, const Ctx *ctx, Func slot)
{
    QAction *a = menu->addAction(text);
    QObject::connect(a, &QAction::triggered, ctx, slot);
    return a;
}
template <typename Ctx, typename Func>
static QAction *actKey(QMenu *menu, const QString &text, const QKeySequence &key,
                       const Ctx *ctx, Func slot)
{
    QAction *a = act(menu, text, ctx, slot);
    a->setShortcut(key);
    return a;
}

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    m_toolchain = ToolchainConfig::load();
    m_dark = QSettings().value("ui/dark", false).toBool();
    setupUi();
    setupMenus();
    applyTheme(m_dark);

    connect(&m_projectManager, &ProjectManager::projectChanged, this, &MainWindow::refreshProjectTree);
    connect(&m_pipeline, &BuildPipeline::logLine, this, &MainWindow::appendBuildLog);
    connect(&m_pipeline, &BuildPipeline::stageStarted, this, &MainWindow::onBuildStageStarted);
    connect(&m_pipeline, &BuildPipeline::buildFinished, this, &MainWindow::onBuildFinished);
    connect(&m_flash, &FlashManager::logLine, this, [this](const QString &line) {
        m_flashLog->appendPlainText(line);
        m_bottomTabs->setCurrentWidget(m_flashLog);
        appendFlashLogFile(line);
    });
    connect(&m_flash, &FlashManager::flashFinished, this, &MainWindow::onFlashFinished);
    connect(&m_sim, &SimManager::logLine, this, [this](const QString &line) {
        m_simLog->appendPlainText(line);
    });
    connect(&m_sim, &SimManager::simFinished, this, &MainWindow::onSimFinished);
    connect(&m_sim, &SimManager::waveformReady, this, &MainWindow::onWaveformReady);

    refreshProjectTree();
    statusBar()->showMessage(tr("就绪 — 新建或打开一个工程开始使用"));
}

void MainWindow::setupUi()
{
    setWindowTitle("ISE(LTS) — BASYS2 原生开发工具");
    resize(1280, 800);

    m_editorTabs = new QTabWidget;
    m_editorTabs->setTabsClosable(true);
    m_editorTabs->setMovable(true);
    m_editorTabs->setDocumentMode(true);
    connect(m_editorTabs, &QTabWidget::tabCloseRequested, this, [this](int index) {
        auto *editor = qobject_cast<CodeEditor *>(m_editorTabs->widget(index));
        if (!editor)
            return;
        if (editor->document()->isModified()) {
            const auto ret = QMessageBox::question(this, tr("保存文件"),
                tr("文件已修改，是否保存？"),
                QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
            if (ret == QMessageBox::Cancel)
                return;
            if (ret == QMessageBox::Save && !saveFile(editor))
                return;
        }
        m_openEditors.remove(editor->property("filePath").toString());
        m_editorTabs->removeTab(index);
        editor->deleteLater();
    });
    connect(m_editorTabs, &QTabWidget::currentChanged, this, &MainWindow::updateWindowTitle);
    setCentralWidget(m_editorTabs);

    auto *projectDock = new QDockWidget(tr("工程"), this);
    m_projectDock = projectDock;
    m_tree = new QTreeWidget;
    m_tree->setHeaderLabels({tr("文件"), tr("类型")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->setColumnWidth(1, 80);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, &MainWindow::openTreeItem);
    projectDock->setWidget(m_tree);
    addDockWidget(Qt::LeftDockWidgetArea, projectDock);

    auto *outputDock = new QDockWidget(tr("输出"), this);
    m_outputDock = outputDock;
    outputDock->setMinimumHeight(180);
    m_bottomTabs = new QTabWidget;
    m_buildLog = new QPlainTextEdit;
    m_flashLog = new QPlainTextEdit;
    for (auto *view : {m_buildLog, m_flashLog}) {
        view->setReadOnly(true);
        QFont font("Consolas");
        font.setStyleHint(QFont::Monospace);
        font.setPointSize(10);
        view->setFont(font);
    }
    m_report = new ReportWidget;
    m_buildLog->setToolTip(tr("双击含“文件:行号”的日志行可跳转到源码"));
    m_buildLog->viewport()->installEventFilter(this);
    m_bottomTabs->addTab(m_buildLog, tr("构建日志"));
    m_bottomTabs->addTab(m_flashLog, tr("烧录日志"));
    m_bottomTabs->addTab(m_report, tr("资源 / 时序报告"));

    auto *simPanel = new QWidget;
    auto *simLayout = new QVBoxLayout(simPanel);
    simLayout->setContentsMargins(6, 6, 6, 6);
    auto *simCtrl = new QHBoxLayout;
    simCtrl->addWidget(new QLabel(tr("仿真时长 (ns)：")));
    m_simTimeSpin = new QSpinBox;
    m_simTimeSpin->setRange(1000, 1000000000);
    m_simTimeSpin->setSingleStep(100000);
    m_simTimeSpin->setValue(2000000);
    m_simTimeSpin->setGroupSeparatorShown(true);
    simCtrl->addWidget(m_simTimeSpin);
    auto *simRunBtn = new QPushButton(tr("运行仿真"));
    connect(simRunBtn, &QPushButton::clicked, this, &MainWindow::runSimulation);
    simCtrl->addWidget(simRunBtn);
    auto *simStopBtn = new QPushButton(tr("停止"));
    connect(simStopBtn, &QPushButton::clicked, &m_sim, &SimManager::stop);
    simCtrl->addWidget(simStopBtn);
    simCtrl->addStretch();
    simLayout->addLayout(simCtrl);
    m_waveform = new WaveformWidget;
    simLayout->addWidget(m_waveform, 1);
    m_simLog = new QPlainTextEdit;
    m_simLog->setReadOnly(true);
    m_simLog->setMaximumHeight(90);
    QFont simFont("Consolas");
    simFont.setStyleHint(QFont::Monospace);
    simFont.setPointSize(9);
    m_simLog->setFont(simFont);
    simLayout->addWidget(m_simLog);
    m_bottomTabs->addTab(simPanel, tr("仿真波形"));

    outputDock->setWidget(m_bottomTabs);
    addDockWidget(Qt::BottomDockWidgetArea, outputDock);
    resizeDocks({outputDock}, {220}, Qt::Vertical);
    resizeDocks({projectDock}, {300}, Qt::Horizontal);

    m_statusLabel = new QLabel(tr("空闲"));
    m_deviceLabel = new QLabel;
    m_progress = new QProgressBar;
    m_progress->setRange(0, BuildPipeline::StageCount);
    m_progress->setValue(0);
    m_progress->setFixedWidth(180);
    m_progress->setVisible(false);
    statusBar()->addWidget(m_statusLabel, 1);
    statusBar()->addPermanentWidget(m_progress);
    statusBar()->addPermanentWidget(m_deviceLabel);
}

void MainWindow::setupMenus()
{
    auto *fileMenu = menuBar()->addMenu(tr("文件(&F)"));
    auto *newAct = actKey(fileMenu, tr("新建工程(&N)…"), QKeySequence::New, this, &MainWindow::newProject);
    newAct->setIcon(QIcon(":/icons/new-project.svg"));
    newAct->setToolTip(tr("新建工程 (Ctrl+N)"));
    auto *openAct = actKey(fileMenu, tr("打开工程(&O)…"), QKeySequence::Open, this, &MainWindow::openProject);
    openAct->setIcon(QIcon(":/icons/open-project.svg"));
    openAct->setToolTip(tr("打开工程 (Ctrl+O)"));
    m_recentMenu = fileMenu->addMenu(tr("最近工程(&R)"));
    rebuildRecentMenu();
    fileMenu->addSeparator();
    m_saveAction = actKey(fileMenu, tr("保存文件(&S)"), QKeySequence::Save, this, &MainWindow::saveCurrentFile);
    m_saveAllAction = actKey(fileMenu, tr("全部保存"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), this, &MainWindow::saveAllFiles);
    fileMenu->addSeparator();
    act(fileMenu, tr("添加 Verilog 源文件…"), this, &MainWindow::addSourceFile);
    act(fileMenu, tr("添加 UCF 约束文件…"), this, &MainWindow::addConstraintFile);
    act(fileMenu, tr("移除选中文件"), this, &MainWindow::removeSelectedFile);
    act(fileMenu, tr("设置顶层模块…"), this, &MainWindow::setTopModule);
    fileMenu->addSeparator();
    actKey(fileMenu, tr("退出(&X)"), QKeySequence::Quit, this, &QWidget::close);

    auto *buildMenu = menuBar()->addMenu(tr("构建(&B)"));
    m_buildAction = actKey(buildMenu, tr("一键构建"), QKeySequence(Qt::Key_F5), this, [this] { startBuild(false); });
    m_buildAction->setIcon(QIcon(":/icons/build.svg"));
    m_buildAction->setToolTip(tr("一键构建 (F5) — 输入未变化时复用增量缓存"));
    m_rebuildAction = actKey(buildMenu, tr("强制重新构建（忽略增量缓存）"), QKeySequence(Qt::CTRL | Qt::Key_F5), this, [this] { startBuild(true); });
    m_rebuildAction->setIcon(QIcon(":/icons/rebuild.svg"));
    m_stopAction = actKey(buildMenu, tr("停止构建"), QKeySequence(Qt::SHIFT | Qt::Key_F5), this, &MainWindow::stopBuild);
    m_stopAction->setIcon(QIcon(":/icons/stop-build.svg"));
    m_stopAction->setToolTip(tr("停止构建 (Shift+F5)"));
    m_stopAction->setEnabled(false);

    auto *viewMenu = menuBar()->addMenu(tr("视图(&V)"));
    viewMenu->addAction(m_projectDock->toggleViewAction());
    viewMenu->addAction(m_outputDock->toggleViewAction());
    viewMenu->addSeparator();
    auto *darkAct = viewMenu->addAction(tr("深色主题"));
    darkAct->setCheckable(true);
    darkAct->setChecked(m_dark);
    connect(darkAct, &QAction::toggled, this, &MainWindow::toggleDarkTheme);

    auto *snippetMenu = menuBar()->addMenu(tr("代码模板(&I)"));
    for (const auto &key : CodeEditor::snippetKeys()) {
        act(snippetMenu, key, this, [this, key] {
            auto *editor = qobject_cast<CodeEditor *>(m_editorTabs->currentWidget());
            if (editor)
                editor->insertSnippet(key);
            else
                statusBar()->showMessage(tr("请先打开一个源文件再插入模板"), 4000);
        });
    }

    auto *toolsMenu = menuBar()->addMenu(tr("工具(&T)"));
    m_flashAction = actKey(toolsMenu, tr("烧录比特流"), QKeySequence(Qt::Key_F7), this, &MainWindow::flashBoard);
    m_flashAction->setIcon(QIcon(":/icons/flash-bit.svg"));
    m_flashAction->setToolTip(tr("烧录比特流 (F7) — 含器件预检与 IDCODE 校验"));
    m_flashPlatformAction = actKey(toolsMenu, tr("烧录到 Flash（断电保持）"), QKeySequence(Qt::Key_F8), this, &MainWindow::flashPlatform);
    m_flashPlatformAction->setIcon(QIcon(":/icons/flash-platform.svg"));
    m_flashPlatformAction->setToolTip(tr("烧录到平台 Flash (F8) — 断电保持"));
    act(toolsMenu, tr("检测板卡"), this, &MainWindow::detectBoard);
    toolsMenu->addSeparator();
    m_simAction = actKey(toolsMenu, tr("运行仿真"), QKeySequence(Qt::Key_F6), this, &MainWindow::runSimulation);
    toolsMenu->addSeparator();
    act(toolsMenu, tr("引脚约束可视化(&P)…"), this, &MainWindow::showPinTool);
    toolsMenu->addSeparator();
    act(toolsMenu, tr("工具链设置…"), this, &MainWindow::editToolchain);

    auto *helpMenu = menuBar()->addMenu(tr("帮助(&H)"));
    act(helpMenu, tr("关于"), this, [this] {
        QMessageBox::about(this, tr("关于 ISE(LTS)"),
            tr("<b>ISE(LTS) v0.8.0</b><br>"
               "BASYS2（Spartan-3E）Win11 / Linux 原生开发工具。<br>"
               "构建：silinx-fpga 一体化综合/布线/时序/比特流；烧录：Digilent Adept（含平台 Flash 持久化）；仿真：Icarus Verilog + VCD 波形。<br>"
               "发行包内置 Node.js + silinx-fpga / Icarus Verilog / GHDL（tools/ 目录，开箱即用）；安装包会在安装向导中引导安装 Digilent Adept（便携版安装器在 tools/adept）。<br>"
               "运行期间新安装的工具无需重启即可被识别；工具链路径与命令模板可在“工具链设置”中配置。"));
    });

    auto *toolbar = addToolBar(tr("主工具栏"));
    toolbar->setMovable(false);
    toolbar->setToolButtonStyle(Qt::ToolButtonIconOnly);
    toolbar->setIconSize(QSize(20, 20));
    toolbar->addAction(newAct);
    toolbar->addAction(openAct);
    toolbar->addSeparator();
    toolbar->addAction(m_buildAction);
    toolbar->addAction(m_stopAction);
    toolbar->addSeparator();
    toolbar->addAction(m_flashAction);
    toolbar->addAction(m_flashPlatformAction);
}

void MainWindow::newProject()
{
    if (!confirmDiscardUnsaved())
        return;
    QDialog dlg(this);
    dlg.setWindowTitle(tr("新建工程"));
    auto *form = new QFormLayout(&dlg);
    auto *nameEdit = new QLineEdit("blinky");
    auto *dirEdit = new QLineEdit(QDir::homePath() + "/iselts-projects");
    auto *browse = new QPushButton(tr("浏览…"));
    auto *dirRow = new QWidget;
    auto *h = new QHBoxLayout(dirRow);
    h->setContentsMargins(0, 0, 0, 0);
    h->addWidget(dirEdit, 1);
    h->addWidget(browse);
    connect(browse, &QPushButton::clicked, &dlg, [&] {
        const QString d = QFileDialog::getExistingDirectory(&dlg, tr("选择工程父目录"), dirEdit->text());
        if (!d.isEmpty())
            dirEdit->setText(d);
    });
    auto *deviceCombo = new QComboBox;
    deviceCombo->addItems(ProjectManager::supportedDevices());
    form->addRow(tr("工程名"), nameEdit);
    form->addRow(tr("位置"), dirRow);
    form->addRow(tr("目标器件"), deviceCombo);
    auto *buttons = new QDialogButtonBox(QDialogButtonBox::Ok | QDialogButtonBox::Cancel);
    connect(buttons, &QDialogButtonBox::accepted, &dlg, &QDialog::accept);
    connect(buttons, &QDialogButtonBox::rejected, &dlg, &QDialog::reject);
    form->addRow(buttons);
    if (dlg.exec() != QDialog::Accepted)
        return;
    const QString name = nameEdit->text().trimmed();
    if (name.isEmpty()) {
        QMessageBox::warning(this, tr("新建工程"), tr("工程名不能为空"));
        return;
    }
    QString error;
    const QString dir = QDir(dirEdit->text()).filePath(name);
    if (!m_projectManager.createProject(dir, name, deviceCombo->currentText(), &error)) {
        QMessageBox::warning(this, tr("新建工程"), error);
        return;
    }
    statusBar()->showMessage(tr("工程已创建：%1").arg(dir));
}

bool MainWindow::openProjectFile(const QString &path)
{
    QString error;
    if (!m_projectManager.openProject(path, &error)) {
        QMessageBox::warning(this, tr("打开工程"), error);
        return false;
    }
    statusBar()->showMessage(tr("工程已打开：%1").arg(m_projectManager.project().name));
    recordRecentProject(path);
    if (!m_projectManager.project().sources.isEmpty())
        openFileInEditor(m_projectManager.project().sources.first());
    return true;
}

void MainWindow::openProject()
{
    if (!confirmDiscardUnsaved())
        return;
    const QString file = QFileDialog::getOpenFileName(this, tr("打开工程"), QString(),
                                                      tr("ISE(LTS) 工程 (*.ilsproj)"));
    if (file.isEmpty())
        return;
    openProjectFile(file);
}

CodeEditor *MainWindow::openFileInEditor(const QString &path)
{
    const QString canonical = QFileInfo(path).absoluteFilePath();
    if (m_openEditors.contains(canonical)) {
        auto *editor = m_openEditors.value(canonical);
        m_editorTabs->setCurrentWidget(editor);
        return editor;
    }
    QFile f(canonical);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("打开文件"), tr("无法读取文件：%1").arg(canonical));
        return nullptr;
    }
    auto *editor = new CodeEditor;
    if (m_dark) {
        QPalette pal = editor->palette();
        pal.setColor(QPalette::Base, QColor(24, 25, 28));
        pal.setColor(QPalette::Text, QColor(214, 214, 214));
        editor->setPalette(pal);
    }
    editor->setDark(m_dark);
    editor->setPlainText(QString::fromUtf8(f.readAll()));
    editor->document()->setModified(false);
    editor->setProperty("filePath", canonical);
    if (canonical.endsWith(".ucf", Qt::CaseInsensitive))
        new UcfHighlighter(editor->document());
    else
        new VerilogHighlighter(editor->document());
    const int idx = m_editorTabs->addTab(editor, QFileInfo(canonical).fileName());
    m_editorTabs->setTabToolTip(idx, canonical);
    m_editorTabs->setCurrentIndex(idx);
    m_openEditors.insert(canonical, editor);
    connect(editor->document(), &QTextDocument::modificationChanged, this, [this, editor](bool modified) {
        const int i = m_editorTabs->indexOf(editor);
        if (i >= 0) {
            QString title = QFileInfo(editor->property("filePath").toString()).fileName();
            if (modified)
                title += " *";
            m_editorTabs->setTabText(i, title);
        }
        updateWindowTitle();
    });
    return editor;
}

bool MainWindow::saveFile(CodeEditor *editor)
{
    if (!editor)
        return false;
    const QString path = editor->property("filePath").toString();
    QFile f(path);
    if (!f.open(QIODevice::WriteOnly | QIODevice::Text)) {
        QMessageBox::warning(this, tr("保存文件"), tr("无法写入：%1").arg(path));
        return false;
    }
    f.write(editor->toPlainText().toUtf8());
    editor->document()->setModified(false);
    statusBar()->showMessage(tr("已保存：%1").arg(path), 3000);
    if (path.endsWith(".ucf", Qt::CaseInsensitive) && m_pinsDlg && m_pinsDlg->isVisible())
        m_pins->refresh(m_projectManager.project());
    return true;
}

void MainWindow::saveCurrentFile()
{
    saveFile(qobject_cast<CodeEditor *>(m_editorTabs->currentWidget()));
}

void MainWindow::saveAllFiles()
{
    for (auto *editor : m_openEditors)
        if (editor->document()->isModified())
            saveFile(editor);
}

bool MainWindow::confirmDiscardUnsaved()
{
    bool anyModified = false;
    for (auto *editor : m_openEditors)
        anyModified |= editor->document()->isModified();
    if (!anyModified)
        return true;
    const auto ret = QMessageBox::question(this, tr("未保存的修改"),
        tr("有文件尚未保存，是否全部保存？"),
        QMessageBox::SaveAll | QMessageBox::Discard | QMessageBox::Cancel);
    if (ret == QMessageBox::Cancel)
        return false;
    if (ret == QMessageBox::SaveAll)
        saveAllFiles();
    return true;
}

void MainWindow::addSourceFile()
{
    if (!m_projectManager.hasProject()) {
        QMessageBox::information(this, tr("添加文件"), tr("请先新建或打开工程"));
        return;
    }
    const QString file = QFileDialog::getOpenFileName(this, tr("添加 Verilog 源文件"),
                                                      m_projectManager.project().dir, "Verilog (*.v)");
    if (file.isEmpty())
        return;
    QString error;
    if (!m_projectManager.addSourceFile(file, &error))
        QMessageBox::warning(this, tr("添加文件"), error);
}

void MainWindow::addConstraintFile()
{
    if (!m_projectManager.hasProject()) {
        QMessageBox::information(this, tr("添加文件"), tr("请先新建或打开工程"));
        return;
    }
    const QString file = QFileDialog::getOpenFileName(this, tr("添加 UCF 约束文件"),
                                                      m_projectManager.project().dir, "UCF (*.ucf)");
    if (file.isEmpty())
        return;
    QString error;
    if (!m_projectManager.addConstraintFile(file, &error))
        QMessageBox::warning(this, tr("添加文件"), error);
}

void MainWindow::removeSelectedFile()
{
    auto *item = m_tree->currentItem();
    if (!item || !item->parent())
        return;
    const QString path = item->data(0, Qt::UserRole).toString();
    if (path.isEmpty())
        return;
    if (QMessageBox::question(this, tr("移除文件"),
            tr("从工程中移除 %1？（不会删除磁盘文件）").arg(QFileInfo(path).fileName()))
        != QMessageBox::Yes)
        return;
    m_projectManager.removeFile(path);
}

void MainWindow::setTopModule()
{
    if (!m_projectManager.hasProject())
        return;
    bool ok = false;
    const QString top = QInputDialog::getText(this, tr("设置顶层模块"), tr("顶层模块名："),
                                              QLineEdit::Normal, m_projectManager.project().topModule, &ok);
    if (ok && !top.trimmed().isEmpty()) {
        QString error;
        m_projectManager.setTopModule(top, &error);
    }
}

void MainWindow::openTreeItem(QTreeWidgetItem *item, int)
{
    if (!item || !item->parent())
        return;
    const QString path = item->data(0, Qt::UserRole).toString();
    if (!path.isEmpty())
        openFileInEditor(path);
}

void MainWindow::refreshProjectTree()
{
    m_tree->clear();
    if (m_pinsDlg && m_pinsDlg->isVisible())
        m_pins->refresh(m_projectManager.project());
    if (!m_projectManager.hasProject()) {
        m_deviceLabel->clear();
        updateWindowTitle();
        return;
    }
    const auto &p = m_projectManager.project();
    auto *root = new QTreeWidgetItem(m_tree, {p.name, ""});
    root->setExpanded(true);
    auto *srcGroup = new QTreeWidgetItem(root, {tr("Verilog 源文件"), ""});
    for (const auto &s : p.sources) {
        auto *item = new QTreeWidgetItem(srcGroup, {QFileInfo(s).fileName(), "Verilog"});
        item->setData(0, Qt::UserRole, s);
        item->setToolTip(0, s);
    }
    auto *conGroup = new QTreeWidgetItem(root, {tr("引脚约束"), ""});
    for (const auto &c : p.constraints) {
        auto *item = new QTreeWidgetItem(conGroup, {QFileInfo(c).fileName(), "UCF"});
        item->setData(0, Qt::UserRole, c);
        item->setToolTip(0, c);
    }
    srcGroup->setExpanded(true);
    conGroup->setExpanded(true);
    m_deviceLabel->setText(tr("器件：%1 | 顶层：%2").arg(p.device, p.topModule));
    updateWindowTitle();
}

void MainWindow::startBuild(bool force)
{
    if (m_pipeline.isRunning())
        return;
    m_toolchain.refreshMissing(); // 运行期间新装的工具无需重启即可生效
    if (!m_projectManager.hasProject()) {
        QMessageBox::information(this, tr("构建"), tr("请先新建或打开工程"));
        return;
    }
    saveAllFiles();
    m_buildLog->clear();
    m_report->clear();
    for (const auto &s : m_projectManager.project().sources) {
        QFile f(s);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QStringList warns = CodeEditor::structuralCheck(QString::fromUtf8(f.readAll()));
            for (const auto &w : warns)
                m_buildLog->appendPlainText(tr("[结构检查] %1：%2").arg(QFileInfo(s).fileName(), w));
        }
    }
    m_bottomTabs->setCurrentWidget(m_buildLog);
    m_progress->setVisible(true);
    m_progress->setValue(0);
    setBuildActionsEnabled(false);
    m_pipeline.start(m_projectManager.project(), m_toolchain, force);
}

void MainWindow::stopBuild()
{
    m_pipeline.stop();
}

void MainWindow::recordRecentProject(const QString &path)
{
    QSettings s;
    QStringList recent = s.value("recentProjects").toStringList();
    const QString canonical = QFileInfo(path).absoluteFilePath();
    recent.removeAll(canonical);
    recent.prepend(canonical);
    while (recent.size() > 8)
        recent.removeLast();
    s.setValue("recentProjects", recent);
    rebuildRecentMenu();
}

void MainWindow::rebuildRecentMenu()
{
    if (!m_recentMenu)
        return;
    m_recentMenu->clear();
    QSettings s;
    const QStringList recent = s.value("recentProjects").toStringList();
    if (recent.isEmpty()) {
        m_recentMenu->addAction(tr("（无）"))->setEnabled(false);
        return;
    }
    for (const auto &p : recent) {
        auto *act = m_recentMenu->addAction(QFileInfo(p).fileName() + "  —  " + QDir::toNativeSeparators(p));
        connect(act, &QAction::triggered, this, [this, p] {
            if (confirmDiscardUnsaved())
                openProjectFile(p);
        });
    }
    m_recentMenu->addSeparator();
    act(m_recentMenu, tr("清空列表"), this, [] {
        QSettings().setValue("recentProjects", QStringList());
    });
}

void MainWindow::toggleDarkTheme(bool on)
{
    m_dark = on;
    QSettings().setValue("ui/dark", on);
    applyTheme(on);
}

void MainWindow::applyTheme(bool dark)
{
    if (dark) {
        qApp->setStyle(QStyleFactory::create("Fusion"));
        QPalette pal;
        pal.setColor(QPalette::Window, QColor(30, 31, 34));
        pal.setColor(QPalette::WindowText, QColor(214, 214, 214));
        pal.setColor(QPalette::Base, QColor(24, 25, 28));
        pal.setColor(QPalette::AlternateBase, QColor(38, 39, 42));
        pal.setColor(QPalette::Text, QColor(214, 214, 214));
        pal.setColor(QPalette::Button, QColor(45, 46, 50));
        pal.setColor(QPalette::ButtonText, QColor(214, 214, 214));
        pal.setColor(QPalette::Highlight, QColor(74, 144, 217));
        pal.setColor(QPalette::HighlightedText, QColor(255, 255, 255));
        pal.setColor(QPalette::ToolTipBase, QColor(45, 46, 50));
        pal.setColor(QPalette::ToolTipText, QColor(214, 214, 214));
        qApp->setPalette(pal);
        qApp->setStyleSheet("QToolTip{color:#d6d6d6;background:#2d2e32;border:1px solid #555;}");
    } else {
        qApp->setStyle(QStyleFactory::create("WindowsVista"));
        qApp->setPalette(QApplication::style()->standardPalette());
        qApp->setStyleSheet(QString());
    }
    for (auto *editor : m_openEditors) {
        QPalette pal = editor->palette();
        pal.setColor(QPalette::Base, dark ? QColor(24, 25, 28) : QColor(255, 255, 255));
        pal.setColor(QPalette::Text, dark ? QColor(214, 214, 214) : QColor(0, 0, 0));
        editor->setPalette(pal);
        editor->setDark(dark);
    }
    if (m_waveform)
        m_waveform->setDark(dark);
    if (m_pins)
        m_pins->setDark(dark);
}

void MainWindow::showPinTool()
{
    if (!m_pinsDlg) {
        m_pinsDlg = new PinConstraintDialog(this);
        m_pins = m_pinsDlg->widget;
        m_pins->setDark(m_dark);
        connect(m_pins, &PinConstraintWidget::jumpTo, this, [this](const QString &file, int line) {
            if (auto *editor = openFileInEditor(file))
                editor->gotoLine(line);
        });
        connect(m_pins, &PinConstraintWidget::constraintFileAdded, this, [this](const QString &path) {
            QString error;
            if (m_projectManager.addConstraintFile(path, &error))
                m_projectManager.save(&error);
            refreshProjectTree();
        });
        connect(m_pins, &PinConstraintWidget::ucfWritten, this, [this](const QString &path) {
            reloadEditorIfUnmodified(path);
            refreshProjectTree();
            statusBar()->showMessage(tr("已生成 UCF：%1").arg(path), 5000);
        });
    }
    m_pins->refresh(m_projectManager.project());
    m_pinsDlg->show();
    m_pinsDlg->raise();
    m_pinsDlg->activateWindow();
}

void MainWindow::reloadEditorIfUnmodified(const QString &path)
{
    auto it = m_openEditors.find(path);
    if (it == m_openEditors.end())
        return;
    CodeEditor *editor = it.value();
    if (editor->document()->isModified()) {
        statusBar()->showMessage(
            tr("%1 在编辑器中有未保存修改，未自动重载，请手动处理").arg(QFileInfo(path).fileName()), 6000);
        return;
    }
    QFile f(path);
    if (f.open(QIODevice::ReadOnly | QIODevice::Text))
        editor->setPlainText(QString::fromUtf8(f.readAll()));
    editor->document()->setModified(false);
}

void MainWindow::setBuildActionsEnabled(bool idle)
{
    m_buildAction->setEnabled(idle);
    m_rebuildAction->setEnabled(idle);
    m_stopAction->setEnabled(!idle);
}

void MainWindow::appendBuildLog(const QString &line)
{
    m_buildLog->appendPlainText(line);
}

void MainWindow::onBuildStageStarted(int stage, const QString &name)
{
    m_progress->setValue(stage);
    m_statusLabel->setText(tr("构建中：%1").arg(name));
}

void MainWindow::onBuildFinished(bool ok, const QString &summary)
{
    m_progress->setValue(ok ? BuildPipeline::StageCount : m_progress->value());
    m_progress->setVisible(false);
    setBuildActionsEnabled(true);
    m_statusLabel->setText(ok ? tr("构建成功") : tr("构建失败"));
    statusBar()->showMessage(summary, 10000);
    if (ok) {
        loadReport();
        if (m_pins)
            m_pins->refresh(m_projectManager.project());
    } else if (!summary.contains(tr("已停止"))) {
        const QString explanation = ErrorExplainer::explainBuild(m_buildLog->toPlainText(),
                                                                 m_projectManager.project().buildDir());
        if (!explanation.isEmpty())
            m_buildLog->appendPlainText(explanation);
    }
}

void MainWindow::loadReport()
{
    m_report->load(m_projectManager.project().buildDir(), m_projectManager.project().topModule);
    m_bottomTabs->setCurrentWidget(m_report);
}

void MainWindow::flashBoard()
{
    if (m_flash.isBusy())
        return;
    m_toolchain.refreshMissing(); // 运行期间安装的 Adept 无需重启即可被找到
    if (!m_projectManager.hasProject()) {
        QMessageBox::information(this, tr("烧录"), tr("请先新建或打开工程"));
        return;
    }
    const auto &p = m_projectManager.project();
    const QString bit = QDir(p.buildDir()).filePath(p.topModule + ".bit");
    m_bottomTabs->setCurrentWidget(m_flashLog);
    m_flash.flash(bit, p.dir, m_toolchain);
}

void MainWindow::flashPlatform()
{
    if (m_flash.isBusy())
        return;
    m_toolchain.refreshMissing();
    if (!m_projectManager.hasProject()) {
        QMessageBox::information(this, tr("Flash 烧录"), tr("请先新建或打开工程"));
        return;
    }
    const auto &p = m_projectManager.project();
    const QString bit = QDir(p.buildDir()).filePath(p.topModule + ".bit");
    m_bottomTabs->setCurrentWidget(m_flashLog);
    m_flashLog->appendPlainText(tr("[提示] Flash 烧录完成后，按板上 PROG 键或重新上电即可从 Flash 自动加载程序。"));
    m_flash.flashPlatform(bit, p.dir, m_toolchain);
}

void MainWindow::startSimulation()
{
    runSimulation();
}

void MainWindow::runSimulation()
{
    if (m_sim.isBusy())
        return;
    m_toolchain.refreshMissing();
    if (!m_projectManager.hasProject()) {
        QMessageBox::information(this, tr("仿真"), tr("请先新建或打开工程"));
        return;
    }
    saveAllFiles();
    m_bottomTabs->setCurrentIndex(m_bottomTabs->count() - 1);
    m_simLog->clear();
    m_sim.simulate(m_projectManager.project(), m_toolchain.simulatorPath, m_toolchain.ghdlPath,
                   quint64(m_simTimeSpin->value()));
}

void MainWindow::onSimFinished(bool ok, const QString &summary)
{
    m_simLog->appendPlainText(QString("=== %1 ===").arg(summary));
    m_statusLabel->setText(summary);
    statusBar()->showMessage(summary, 8000);
}

void MainWindow::onWaveformReady(const VcdData &data)
{
    m_waveform->setData(data);
}

void MainWindow::detectBoard()
{
    if (m_flash.isBusy())
        return;
    m_toolchain.refreshMissing();
    m_bottomTabs->setCurrentWidget(m_flashLog);
    m_flash.detectBoard(m_toolchain);
}

void MainWindow::onFlashFinished(bool ok, const QString &summary)
{
    m_flashLog->appendPlainText(QString("=== %1 ===").arg(summary));
    appendFlashLogFile(QString("=== %1 ===").arg(summary));
    if (!ok) {
        const QString explanation = ErrorExplainer::explainFlash(m_flashLog->toPlainText());
        if (!explanation.isEmpty()) {
            m_flashLog->appendPlainText(explanation);
            appendFlashLogFile(explanation);
        }
    }
    m_statusLabel->setText(summary);
    statusBar()->showMessage(summary, 8000);
}

// 烧录日志同步落盘到工程 build/flash.log，便于无界面排查与反馈附带日志
void MainWindow::appendFlashLogFile(const QString &line)
{
    if (!m_projectManager.hasProject())
        return;
    QFile f(QDir(m_projectManager.project().buildDir()).filePath("flash.log"));
    if (f.open(QIODevice::Append | QIODevice::Text))
        f.write(line.toUtf8() + '\n');
}

void MainWindow::editToolchain()
{
    ToolchainDialog dlg(m_toolchain, this);
    if (dlg.exec() == QDialog::Accepted) {
        m_toolchain = dlg.config();
        m_toolchain.save();
        statusBar()->showMessage(tr("工具链设置已保存"), 4000);
    }
}

void MainWindow::jumpFromLog()
{
    const QString line = m_buildLog->textCursor().block().text();
    static const QRegularExpression re("([\\w./\\\\-]+\\.(?:v|ucf)):(\\d+)");
    const auto match = re.match(line);
    if (!match.hasMatch())
        return;
    QString file = match.captured(1);
    const int lineNo = match.captured(2).toInt();
    if (!QFileInfo::exists(file) && m_projectManager.hasProject())
        file = QDir(m_projectManager.project().dir).filePath(file);
    if (!QFileInfo::exists(file))
        return;
    if (auto *editor = openFileInEditor(file))
        editor->gotoLine(lineNo);
}

void MainWindow::updateWindowTitle()
{
    QString title = "ISE(LTS)";
    if (m_projectManager.hasProject())
        title += " — " + m_projectManager.project().name;
    if (auto *editor = qobject_cast<CodeEditor *>(m_editorTabs->currentWidget())) {
        title += " — " + QFileInfo(editor->property("filePath").toString()).fileName();
        if (editor->document()->isModified())
            title += " *";
    }
    setWindowTitle(title);
}

void MainWindow::closeEvent(QCloseEvent *event)
{
    if (m_pipeline.isRunning())
        m_pipeline.stop();
    if (m_flash.isBusy())
        m_flash.stop();
    if (!confirmDiscardUnsaved()) {
        event->ignore();
        return;
    }
    event->accept();
}

bool MainWindow::eventFilter(QObject *watched, QEvent *event)
{
    if (watched == m_buildLog->viewport() && event->type() == QEvent::MouseButtonDblClick) {
        auto *me = static_cast<QMouseEvent *>(event);
        QTextCursor cursor = m_buildLog->cursorForPosition(me->pos());
        m_buildLog->setTextCursor(cursor);
        jumpFromLog();
        return true;
    }
    return QMainWindow::eventFilter(watched, event);
}