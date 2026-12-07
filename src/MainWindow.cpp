#include "MainWindow.h"
#include "CodeEditor.h"
#include "Highlighter.h"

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
#include <QInputDialog>
#include <QLabel>
#include <QLineEdit>
#include <QMenuBar>
#include <QMessageBox>
#include <QProgressBar>
#include <QPushButton>
#include <QRegularExpression>
#include <QStatusBar>
#include <QTabWidget>
#include <QTextBlock>
#include <QToolBar>
#include <QTreeWidget>
#include <QVBoxLayout>

MainWindow::MainWindow(QWidget *parent) : QMainWindow(parent)
{
    m_toolchain = ToolchainConfig::load();
    setupUi();
    setupMenus();

    connect(&m_projectManager, &ProjectManager::projectChanged, this, &MainWindow::refreshProjectTree);
    connect(&m_pipeline, &BuildPipeline::logLine, this, &MainWindow::appendBuildLog);
    connect(&m_pipeline, &BuildPipeline::stageStarted, this, &MainWindow::onBuildStageStarted);
    connect(&m_pipeline, &BuildPipeline::buildFinished, this, &MainWindow::onBuildFinished);
    connect(&m_flash, &FlashManager::logLine, this, [this](const QString &line) {
        m_flashLog->appendPlainText(line);
        m_bottomTabs->setCurrentWidget(m_flashLog);
    });
    connect(&m_flash, &FlashManager::flashFinished, this, &MainWindow::onFlashFinished);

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
    m_tree = new QTreeWidget;
    m_tree->setHeaderLabels({tr("文件"), tr("类型")});
    m_tree->header()->setSectionResizeMode(0, QHeaderView::Stretch);
    m_tree->setColumnWidth(1, 80);
    connect(m_tree, &QTreeWidget::itemDoubleClicked, this, &MainWindow::openTreeItem);
    projectDock->setWidget(m_tree);
    addDockWidget(Qt::LeftDockWidgetArea, projectDock);

    auto *outputDock = new QDockWidget(tr("输出"), this);
    m_bottomTabs = new QTabWidget;
    m_buildLog = new QPlainTextEdit;
    m_flashLog = new QPlainTextEdit;
    m_reportView = new QPlainTextEdit;
    for (auto *view : {m_buildLog, m_flashLog, m_reportView}) {
        view->setReadOnly(true);
        QFont font("Consolas");
        font.setStyleHint(QFont::Monospace);
        font.setPointSize(10);
        view->setFont(font);
    }
    m_buildLog->setToolTip(tr("双击含“文件:行号”的日志行可跳转到源码"));
    m_buildLog->viewport()->installEventFilter(this);
    m_bottomTabs->addTab(m_buildLog, tr("构建日志"));
    m_bottomTabs->addTab(m_flashLog, tr("烧录日志"));
    m_bottomTabs->addTab(m_reportView, tr("资源 / 时序报告"));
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
    auto *newAct = fileMenu->addAction(tr("新建工程(&N)…"), QKeySequence::New, this, &MainWindow::newProject);
    Q_UNUSED(newAct);
    fileMenu->addAction(tr("打开工程(&O)…"), QKeySequence::Open, this, &MainWindow::openProject);
    fileMenu->addSeparator();
    m_saveAction = fileMenu->addAction(tr("保存文件(&S)"), QKeySequence::Save, this, &MainWindow::saveCurrentFile);
    m_saveAllAction = fileMenu->addAction(tr("全部保存"), QKeySequence(Qt::CTRL | Qt::SHIFT | Qt::Key_S), this, &MainWindow::saveAllFiles);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("添加 Verilog 源文件…"), this, &MainWindow::addSourceFile);
    fileMenu->addAction(tr("添加 UCF 约束文件…"), this, &MainWindow::addConstraintFile);
    fileMenu->addAction(tr("移除选中文件"), this, &MainWindow::removeSelectedFile);
    fileMenu->addAction(tr("设置顶层模块…"), this, &MainWindow::setTopModule);
    fileMenu->addSeparator();
    fileMenu->addAction(tr("退出(&X)"), QKeySequence::Quit, this, &QWidget::close);

    auto *buildMenu = menuBar()->addMenu(tr("构建(&B)"));
    m_buildAction = buildMenu->addAction(tr("一键构建"), QKeySequence(Qt::Key_F5), this, &MainWindow::startBuild);
    m_stopAction = buildMenu->addAction(tr("停止构建"), QKeySequence(Qt::SHIFT | Qt::Key_F5), this, &MainWindow::stopBuild);
    m_stopAction->setEnabled(false);

    auto *toolsMenu = menuBar()->addMenu(tr("工具(&T)"));
    m_flashAction = toolsMenu->addAction(tr("烧录比特流"), QKeySequence(Qt::Key_F7), this, &MainWindow::flashBoard);
    toolsMenu->addAction(tr("检测板卡"), this, &MainWindow::detectBoard);
    toolsMenu->addSeparator();
    toolsMenu->addAction(tr("工具链设置…"), this, &MainWindow::editToolchain);

    auto *helpMenu = menuBar()->addMenu(tr("帮助(&H)"));
    helpMenu->addAction(tr("关于"), this, [this] {
        QMessageBox::about(this, tr("关于 ISE(LTS)"),
            tr("<b>ISE(LTS) v0.3.0（M3 + 实板验证）</b><br>"
               "BASYS2（Spartan-3E）Win11 / Linux 原生开发工具。<br>"
               "构建流程：silinx-fpga 一体化完成 Yosys(WASM) 综合 → nextpnr 布局布线 → 时序分析 → 比特流生成，Digilent Adept（djtgcfg）烧录。<br>"
               "工具链均为开源组件，路径与命令模板可在“工具链设置”中配置。"));
    });

    auto *toolbar = addToolBar(tr("主工具栏"));
    toolbar->setMovable(false);
    toolbar->addAction(tr("新建工程"), this, &MainWindow::newProject);
    toolbar->addAction(tr("打开工程"), this, &MainWindow::openProject);
    toolbar->addSeparator();
    toolbar->addAction(m_buildAction);
    toolbar->addAction(m_stopAction);
    toolbar->addAction(m_flashAction);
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

void MainWindow::startBuild()
{
    if (m_pipeline.isRunning())
        return;
    if (!m_projectManager.hasProject()) {
        QMessageBox::information(this, tr("构建"), tr("请先新建或打开工程"));
        return;
    }
    saveAllFiles();
    m_buildLog->clear();
    m_reportView->clear();
    m_bottomTabs->setCurrentWidget(m_buildLog);
    m_progress->setVisible(true);
    m_progress->setValue(0);
    setBuildActionsEnabled(false);
    m_pipeline.start(m_projectManager.project(), m_toolchain);
}

void MainWindow::stopBuild()
{
    m_pipeline.stop();
}

void MainWindow::setBuildActionsEnabled(bool idle)
{
    m_buildAction->setEnabled(idle);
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
    if (ok)
        loadReport();
}

void MainWindow::loadReport()
{
    const QDir build(m_projectManager.project().buildDir());
    const QString top = m_projectManager.project().topModule;
    QString text;
    const auto append = [&](const QString &path, const QString &title) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            text += QString("===== %1 (%2) =====\n").arg(title, QFileInfo(path).fileName());
            text += QString::fromUtf8(f.readAll());
            text += "\n";
        }
    };
    append(build.filePath(top + "_stat.txt"), tr("资源占用"));
    append(build.filePath("timing.txt"), tr("时序报告"));
    if (text.isEmpty()) {
        m_reportView->setPlainText(tr("未找到报告文件（%1_stat.txt / timing.txt）。\n"
                                      "构建成功后将在此显示资源占用与时序信息。").arg(top));
    } else {
        m_reportView->setPlainText(text);
        m_bottomTabs->setCurrentWidget(m_reportView);
    }
}

void MainWindow::flashBoard()
{
    if (m_flash.isBusy())
        return;
    if (!m_projectManager.hasProject()) {
        QMessageBox::information(this, tr("烧录"), tr("请先新建或打开工程"));
        return;
    }
    const auto &p = m_projectManager.project();
    const QString bit = QDir(p.buildDir()).filePath(p.topModule + ".bit");
    m_bottomTabs->setCurrentWidget(m_flashLog);
    m_flash.flash(bit, p.dir, m_toolchain);
}

void MainWindow::detectBoard()
{
    if (m_flash.isBusy())
        return;
    m_bottomTabs->setCurrentWidget(m_flashLog);
    m_flash.detectBoard(m_toolchain);
}

void MainWindow::onFlashFinished(bool ok, const QString &summary)
{
    m_flashLog->appendPlainText(QString("=== %1 ===").arg(summary));
    m_statusLabel->setText(summary);
    statusBar()->showMessage(summary, 8000);
    Q_UNUSED(ok);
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