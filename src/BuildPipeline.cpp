#include "BuildPipeline.h"
#include "BuildCache.h"
#include "ProcessRunner.h"
#include "VerilogPorts.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>

BuildPipeline::BuildPipeline(QObject *parent) : QObject(parent) {}

QString BuildPipeline::stageName(int stage)
{
    switch (stage) {
    case Synthesize: return QObject::tr("综合 (Yosys/WASM)");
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
    out.replace("{silinx}", QDir::toNativeSeparators(m_config.silinxPath));
    out.replace("{sources}", quotedSources.join(' '));
    out.replace("{top}", m_project.topModule);
    out.replace("{device}", m_project.device);
    QString ucfPath = m_project.primaryUcf();
    if (m_project.constraints.size() > 1) {
        const QString merged = build.filePath("merged.ucf");
        QFile out(merged);
        if (out.open(QIODevice::WriteOnly | QIODevice::Text)) {
            for (const auto &c : m_project.constraints) {
                QFile f(c);
                if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
                    out.write(QString("# ==== %1 ====\n").arg(QFileInfo(c).fileName()).toUtf8());
                    out.write(f.readAll());
                    out.write("\n");
                }
            }
            out.close();
            ucfPath = merged;
        }
    }
    out.replace("{ucf}", QDir::toNativeSeparators(ucfPath));
    out.replace("{bit}", QDir::toNativeSeparators(build.filePath(m_project.topModule + ".bit")));
    out.replace("{builddir}", QDir::toNativeSeparators(m_project.buildDir()));
    return out;
}

void BuildPipeline::start(const ProjectData &project, const ToolchainConfig &config, bool force)
{
    if (m_running)
        return;
    m_project = project;
    m_config = config;
    m_stopping = false;
    m_logLines.clear();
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

    const QString command = expandTemplate(m_config.buildTemplate);
    m_command = command;
    m_fingerprint = BuildCache::fingerprint(project, command);

    if (!force && !m_config.dryRun && BuildCache::isUpToDate(project, m_fingerprint)) {
        const QString bit = QDir(project.buildDir()).filePath(project.topModule + ".bit");
        log(tr("=== 增量构建：工程 %1 ===").arg(project.name));
        log(tr("[增量] 源文件 / 约束 / 器件 / 命令均未变化，复用上次构建产物（Ctrl+F5 强制重建）"));
        for (int i = 0; i < StageCount; ++i) {
            emit stageStarted(i, stageName(i));
            emit stageFinished(i, true);
        }
        finish(true, tr("增量构建：输入未变化，复用 %1（%2 字节）")
                         .arg(bit).arg(QFileInfo(bit).size()));
        return;
    }

    m_running = true;
    m_currentStage = Synthesize;
    log(tr("=== 开始构建：工程 %1 | 器件 %2 | 顶层 %3 ===")
                     .arg(project.name, project.device, project.topModule));
    warnUnconstrainedPorts();
    log(QString("$ %1").arg(command));
    emit stageStarted(Synthesize, stageName(Synthesize));

    if (m_config.dryRun) {
        log(tr("[演示模式] 不实际调用工具链"));
        for (int i = 0; i < StageCount; ++i)
            emit stageFinished(i, true);
        finish(true, tr("演示模式流程校验完成（未生成真实比特流）"));
        return;
    }

    if (m_config.silinxPath.isEmpty() || !QFileInfo::exists(m_config.silinxPath)) {
        emit stageFinished(Synthesize, false);
        fail(tr("silinx-fpga 未配置或路径不存在。发行包已内置工具链（tools/node 目录）；"
                "若使用自行安装的工具链，请执行 npm install -g silinx-fpga 并在“工具 → 工具链设置”中配置，或启用演示模式。"));
        return;
    }

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &BuildPipeline::onProcessOutput);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int code, QProcess::ExitStatus) { onProcessFinished(code); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            log(tr("进程启动失败：%1").arg(m_process->errorString()));
            onProcessFinished(-1);
        }
    });
    if (!ProcessRunner::start(m_process, command, m_project.dir)) {
        onProcessFinished(-1);
    }
}

void BuildPipeline::log(const QString &line)
{
    m_logLines << line;
    emit logLine(line);
}

void BuildPipeline::warnUnconstrainedPorts()
{
    QString source;
    for (const auto &s : m_project.sources) {
        QFile f(s);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            source += QString::fromUtf8(f.readAll()) + "\n";
    }
    const auto ports = VerilogPorts::parseTopPorts(source, m_project.topModule);
    if (ports.isEmpty())
        return; // 解析不了不误报，构建后由网表核对兜底
    const auto constrained = VerilogPorts::constrainedNets(m_project.constraints);
    const QStringList missing = VerilogPorts::missingLocs(ports, constrained);
    if (!missing.isEmpty())
        log(tr("[警告] 以下端口未在 UCF 中指定 LOC，工具链将随机分配引脚（板卡行为可能与预期不符）：%1")
                         .arg(missing.join(", ")));
}

void BuildPipeline::verifyPortsAgainstNetlist()
{
    const QString netlist = QDir(m_project.buildDir()).filePath(m_project.topModule + ".json");
    const auto constrained = VerilogPorts::constrainedNets(m_project.constraints);
    const QStringList missing = VerilogPorts::missingLocsFromNetlist(netlist, m_project.topModule, constrained);
    if (!missing.isEmpty())
        log(tr("[警告] 综合网表核对：以下端口未约束 LOC，本次比特流中为随机引脚：%1").arg(missing.join(", ")));
}

void BuildPipeline::advanceStage(int next)
{
    emit stageFinished(m_currentStage, true);
    m_currentStage = next;
    emit stageStarted(next, stageName(next));
}

void BuildPipeline::onProcessOutput()
{
    if (!m_process)
        return;
    const QString text = QString::fromLocal8Bit(m_process->readAllStandardOutput());
    const auto lines = text.split('\n', Qt::SkipEmptyParts);
    for (const auto &raw : lines) {
        const QString line = raw.trimmed();
        log(line);
        if (m_currentStage == Synthesize && line.contains("Netlist:"))
            advanceStage(PlaceRoute);
        else if (m_currentStage == PlaceRoute && line.contains("Placed and routed"))
            advanceStage(Bitstream);
    }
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
    if (exitCode != 0) {
        emit stageFinished(m_currentStage, false);
        fail(tr("%1 失败（退出码 %2），构建终止。可在日志中双击错误行跳转源码。")
                 .arg(stageName(m_currentStage)).arg(exitCode));
        return;
    }
    emit stageFinished(m_currentStage, true);
    verifyPortsAgainstNetlist();
    BuildCache::store(m_project, m_fingerprint, m_command);
    const QDir build(m_project.buildDir());
    const QString bit = build.filePath(m_project.topModule + ".bit");
    const qint64 size = QFileInfo(bit).size();
    finish(true, tr("构建成功，耗时 %1 s。比特流：%2（%3 字节）")
                     .arg((QDateTime::currentMSecsSinceEpoch() - m_startMs) / 1000.0, 0, 'f', 1)
                     .arg(bit).arg(size));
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
    log(tr("[错误] %1").arg(reason));
    finish(false, reason);
}

void BuildPipeline::finish(bool ok, const QString &summary)
{
    m_running = false;
    m_currentStage = -1;
    log(QString("=== %1 ===").arg(summary));
    if (!m_logLines.isEmpty()) {
        QFile f(QDir(m_project.buildDir()).filePath("build.log"));
        if (f.open(QIODevice::WriteOnly | QIODevice::Text))
            f.write(m_logLines.join('\n').toUtf8());
    }
    emit buildFinished(ok, summary);
}