#include "BuildPipeline.h"
#include "ProcessRunner.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSet>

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

void BuildPipeline::start(const ProjectData &project, const ToolchainConfig &config)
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
    m_running = true;
    m_currentStage = Synthesize;
    emit logLine(tr("=== 开始构建：工程 %1 | 器件 %2 | 顶层 %3 ===")
                     .arg(project.name, project.device, project.topModule));
    warnUnconstrainedPorts();
    emit logLine(QString("$ %1").arg(command));
    emit stageStarted(Synthesize, stageName(Synthesize));

    if (m_config.dryRun) {
        emit logLine(tr("[演示模式] 不实际调用工具链"));
        for (int i = 0; i < StageCount; ++i)
            emit stageFinished(i, true);
        finish(true, tr("演示模式流程校验完成（未生成真实比特流）"));
        return;
    }

    if (m_config.silinxPath.isEmpty() || !QFileInfo::exists(m_config.silinxPath)) {
        emit stageFinished(Synthesize, false);
        fail(tr("silinx-fpga 未配置或路径不存在。请在“工具 → 工具链设置”中配置（npm install -g silinx-fpga），或启用演示模式。"));
        return;
    }

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyReadStandardOutput, this, &BuildPipeline::onProcessOutput);
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int code, QProcess::ExitStatus) { onProcessFinished(code); });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            emit logLine(tr("进程启动失败：%1").arg(m_process->errorString()));
            onProcessFinished(-1);
        }
    });
    if (!ProcessRunner::start(m_process, command, m_project.dir)) {
        onProcessFinished(-1);
    }
}

void BuildPipeline::warnUnconstrainedPorts()
{
    QString source;
    for (const auto &s : m_project.sources) {
        QFile f(s);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            source += QString::fromUtf8(f.readAll()) + "\n";
    }
    const QRegularExpression moduleRe(
        QString("module\\s+%1\\s*\\(([^;]*?)\\)\\s*;").arg(QRegularExpression::escape(m_project.topModule)),
        QRegularExpression::DotMatchesEverythingOption);
    const auto m = moduleRe.match(source);
    if (!m.hasMatch())
        return;

    QSet<QString> constrained;
    QFile ucf(m_project.primaryUcf());
    if (ucf.open(QIODevice::ReadOnly | QIODevice::Text)) {
        const QString text = QString::fromUtf8(ucf.readAll());
        const QRegularExpression locRe("NET\\s+\"([^\"]+)\"\\s+LOC");
        auto it = locRe.globalMatch(text);
        while (it.hasNext())
            constrained.insert(it.next().captured(1));
    }

    QStringList missing;
    const QRegularExpression nameRe("(\\w+)\\s*$");
    const QRegularExpression rangeRe("\\[(\\d+):(\\d+)\\]");
    for (const auto &chunk : m.captured(1).split(',')) {
        const auto nm = nameRe.match(chunk.trimmed());
        if (!nm.hasMatch())
            continue;
        const QString name = nm.captured(1);
        auto range = rangeRe.match(chunk);
        if (!range.hasMatch()) {
            const QRegularExpression declRe(
                QString("(?:input|output|inout)[^;]*?\\[(\\d+):(\\d+)\\][^;]*?\\b%1\\b").arg(name));
            range = declRe.match(source);
        }
        if (range.hasMatch()) {
            const int a = range.captured(1).toInt(), b = range.captured(2).toInt();
            for (int i = qMin(a, b); i <= qMax(a, b); ++i)
                if (!constrained.contains(QString("%1[%2]").arg(name).arg(i)))
                    missing << QString("%1[%2]").arg(name).arg(i);
        } else if (!constrained.contains(name)) {
            missing << name;
        }
    }
    if (!missing.isEmpty())
        emit logLine(tr("[警告] 以下端口未在 UCF 中指定 LOC，工具链将随机分配引脚（板卡行为可能与预期不符）：%1")
                         .arg(missing.join(", ")));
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
        m_logLines << line;
        emit logLine(line);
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
    emit logLine(tr("[错误] %1").arg(reason));
    finish(false, reason);
}

void BuildPipeline::finish(bool ok, const QString &summary)
{
    m_running = false;
    m_currentStage = -1;
    if (!m_logLines.isEmpty()) {
        QFile f(QDir(m_project.buildDir()).filePath("build.log"));
        if (f.open(QIODevice::WriteOnly | QIODevice::Text))
            f.write(m_logLines.join('\n').toUtf8());
    }
    emit logLine(QString("=== %1 ===").arg(summary));
    emit buildFinished(ok, summary);
}