#include "BuildPipeline.h"

#include <QDateTime>
#include <QDir>
#include <QFileInfo>
#include <QProcess>

BuildPipeline::BuildPipeline(QObject *parent) : QObject(parent) {}

QString BuildPipeline::stageName(int stage)
{
    switch (stage) {
    case Synthesize: return QObject::tr("综合 (Yosys)");
    case PlaceRoute: return QObject::tr("布局布线 (nextpnr)");
    case Bitstream: return QObject::tr("比特流生成 (silinx-fpga)");
    default: return QString();
    }
}

QString BuildPipeline::expandTemplate(const QString &tpl) const
{
    const QDir build(m_project.buildDir());
    QStringList quotedSources;
    for (const auto &s : m_project.sources)
        quotedSources << "\"" + QDir::toNativeSeparators(s) + "\"";
    QString out = tpl;
    out.replace("{yosys}", QDir::toNativeSeparators(m_config.yosysPath));
    out.replace("{nextpnr}", QDir::toNativeSeparators(m_config.nextpnrPath));
    out.replace("{silinx}", QDir::toNativeSeparators(m_config.silinxPath));
    out.replace("{sources}", quotedSources.join(' '));
    out.replace("{top}", m_project.topModule);
    out.replace("{device}", m_project.device);
    out.replace("{ucf}", QDir::toNativeSeparators(m_project.primaryUcf()));
    out.replace("{netlist}", QDir::toNativeSeparators(build.filePath(m_project.topModule + ".json")));
    out.replace("{pnrout}", QDir::toNativeSeparators(build.filePath(m_project.topModule + ".pnr.json")));
    out.replace("{report}", QDir::toNativeSeparators(build.filePath("report.txt")));
    out.replace("{bit}", QDir::toNativeSeparators(build.filePath(m_project.topModule + ".bit")));
    out.replace("{builddir}", QDir::toNativeSeparators(m_project.buildDir()));
    return out;
}

void BuildPipeline::start(const ProjectData &project, const ToolchainConfig &config)
{
    if (m_running)
        return;
    m_project = project;
    m_config = config;
    m_stopping = false;
    m_startMs = QDateTime::currentMSecsSinceEpoch();

    if (project.sources.isEmpty()) {
        fail(tr("工程内没有 Verilog 源文件，无法构建"));
        return;
    }
    if (project.constraints.isEmpty()) {
        fail(tr("工程内没有 UCF 约束文件，无法构建"));
        return;
    }
    for (const auto &s : project.sources) {
        if (!QFileInfo::exists(s)) {
            fail(tr("源文件不存在：%1").arg(s));
            return;
        }
    }
    if (!QDir().mkpath(project.buildDir())) {
        fail(tr("无法创建构建目录：%1").arg(project.buildDir()));
        return;
    }

    m_running = true;
    emit logLine(tr("=== 开始构建：工程 %1 | 器件 %2 | 顶层 %3 ===")
                     .arg(project.name, project.device, project.topModule));
    if (m_config.dryRun)
        emit logLine(tr("[演示模式] 不实际调用工具链，仅打印将执行的命令"));
    runStage(Synthesize);
}

void BuildPipeline::runStage(int stage)
{
    m_currentStage = stage;
    emit stageStarted(stage, stageName(stage));

    QString tpl;
    QString toolPath;
    switch (stage) {
    case Synthesize: tpl = m_config.synthTemplate; toolPath = m_config.yosysPath; break;
    case PlaceRoute: tpl = m_config.pnrTemplate; toolPath = m_config.nextpnrPath; break;
    case Bitstream: tpl = m_config.bitTemplate; toolPath = m_config.silinxPath; break;
    default: break;
    }

    const QString command = expandTemplate(tpl);
    emit logLine(QString("[%1] $ %2").arg(stageName(stage), command));

    if (m_config.dryRun) {
        emit logLine(tr("[%1] 演示模式：跳过实际执行").arg(stageName(stage)));
        emit stageFinished(stage, true);
        if (stage + 1 < StageCount) {
            runStage(stage + 1);
        } else {
            finish(true, tr("演示模式流程校验完成（未生成真实比特流）"));
        }
        return;
    }

    if (toolPath.isEmpty() || !QFileInfo::exists(toolPath)) {
        emit stageFinished(stage, false);
        fail(tr("%1 失败：工具未配置或路径不存在。请在“工具 → 工具链设置”中配置，或启用演示模式。")
                 .arg(stageName(stage)));
        return;
    }

    const QStringList args = QProcess::splitCommand(command);
    if (args.isEmpty()) {
        emit stageFinished(stage, false);
        fail(tr("%1 失败：命令模板为空").arg(stageName(stage)));
        return;
    }

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->setWorkingDirectory(m_project.dir);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &BuildPipeline::onProcessOutput);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int code, QProcess::ExitStatus) { onProcessFinished(code); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            emit logLine(tr("进程启动失败：%1").arg(m_process->errorString()));
            onProcessFinished(-1);
        }
    });
    m_process->start(args.first(), args.mid(1));
}

void BuildPipeline::onProcessOutput()
{
    if (!m_process)
        return;
    const QString text = QString::fromLocal8Bit(m_process->readAllStandardOutput());
    const auto lines = text.split('\n', Qt::SkipEmptyParts);
    for (const auto &line : lines)
        emit logLine(line.trimmed());
}

void BuildPipeline::onProcessFinished(int exitCode)
{
    if (!m_process)
        return;
    onProcessOutput();
    m_process->deleteLater();
    m_process = nullptr;

    if (m_stopping) {
        emit stageFinished(m_currentStage, false);
        finish(false, tr("构建已停止"));
        return;
    }
    const bool ok = exitCode == 0;
    emit stageFinished(m_currentStage, ok);
    if (!ok) {
        fail(tr("%1 失败（退出码 %2），构建终止。可在日志中双击错误行跳转源码。")
                 .arg(stageName(m_currentStage)).arg(exitCode));
        return;
    }
    if (m_currentStage + 1 < StageCount) {
        runStage(m_currentStage + 1);
    } else {
        const QDir build(m_project.buildDir());
        const QString bit = build.filePath(m_project.topModule + ".bit");
        finish(true, tr("构建成功，耗时 %1 s。比特流：%2")
                         .arg((QDateTime::currentMSecsSinceEpoch() - m_startMs) / 1000.0, 0, 'f', 1)
                         .arg(bit));
    }
}

void BuildPipeline::stop()
{
    if (!m_running)
        return;
    m_stopping = true;
    if (m_process) {
        m_process->kill();
    } else {
        finish(false, tr("构建已停止"));
    }
}

void BuildPipeline::fail(const QString &reason)
{
    emit logLine(tr("[错误] %1").arg(reason));
    finish(false, reason);
}

void BuildPipeline::finish(bool ok, const QString &summary)
{
    m_running = false;
    m_currentStage = -1;
    emit logLine(QString("=== %1 ===").arg(summary));
    emit buildFinished(ok, summary);
}