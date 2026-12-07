#include "FlashManager.h"
#include "McsGenerator.h"
#include "ProcessRunner.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QSaveFile>

FlashManager::FlashManager(QObject *parent) : QObject(parent) {}

void FlashManager::flash(const QString &bitFile, const QString &workDir, const ToolchainConfig &config)
{
    if (m_busy)
        return;
    if (!QFileInfo::exists(bitFile)) {
        emit logLine(tr("[错误] 比特流不存在：%1，请先执行构建").arg(bitFile));
        emit flashFinished(false, tr("烧录失败：比特流不存在"));
        return;
    }
    QString command = config.flashTemplate;
    command.replace("{loader}", QDir::toNativeSeparators(config.loaderPath));
    command.replace("{bit}", QDir::toNativeSeparators(bitFile));

    if (config.dryRun) {
        emit logLine(tr("[演示模式] $ %1").arg(command));
        emit flashFinished(true, tr("演示模式：烧录命令校验完成（未连接板卡）"));
        return;
    }
    if (config.loaderPath.isEmpty() || !QFileInfo::exists(config.loaderPath)) {
        emit logLine(tr("[错误] 烧录器（djtgcfg）未配置。请在“工具 → 工具链设置”中配置路径。"));
        emit flashFinished(false, tr("烧录失败：烧录器未配置"));
        return;
    }
    run(command, workDir, tr("烧录"));
}

void FlashManager::flashPlatform(const QString &bitFile, const QString &workDir, const ToolchainConfig &config)
{
    if (m_busy)
        return;
    if (!QFileInfo::exists(bitFile)) {
        emit logLine(tr("[错误] 比特流不存在：%1，请先执行构建").arg(bitFile));
        emit flashFinished(false, tr("Flash 烧录失败：比特流不存在"));
        return;
    }
    QString err;
    const QString mcs = McsGenerator::fromBitFile(bitFile, &err);
    if (mcs.isEmpty()) {
        emit logLine(tr("[错误] MCS 生成失败：%1").arg(err));
        emit flashFinished(false, tr("Flash 烧录失败：%1").arg(err));
        return;
    }
    const QString mcsPath = QFileInfo(bitFile).absolutePath() + QStringLiteral("/")
                          + QFileInfo(bitFile).completeBaseName() + QStringLiteral(".mcs");
    QSaveFile out(mcsPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(mcs.toUtf8()) < 0 || !out.commit()) {
        emit logLine(tr("[错误] 无法写入 MCS 文件：%1").arg(mcsPath));
        emit flashFinished(false, tr("Flash 烧录失败：MCS 写入失败"));
        return;
    }
    emit logLine(tr("[Flash] 已生成 %1（%2 字节）").arg(mcsPath).arg(mcs.size()));

    QString command = config.flashPlatformTemplate;
    command.replace("{loader}", QDir::toNativeSeparators(config.loaderPath));
    command.replace("{mcs}", QDir::toNativeSeparators(mcsPath));

    if (config.dryRun) {
        emit logLine(tr("[演示模式] $ %1").arg(command));
        emit flashFinished(true, tr("演示模式：Flash 烧录命令校验完成"));
        return;
    }
    if (config.loaderPath.isEmpty() || !QFileInfo::exists(config.loaderPath)) {
        emit logLine(tr("[错误] 烧录器（djtgcfg）未配置。"));
        emit flashFinished(false, tr("Flash 烧录失败：烧录器未配置"));
        return;
    }
    run(command, workDir, tr("Flash 烧录"));
}

void FlashManager::detectBoard(const ToolchainConfig &config)
{
    if (m_busy)
        return;
    QString command = config.detectTemplate;
    command.replace("{loader}", QDir::toNativeSeparators(config.loaderPath));
    if (config.dryRun) {
        emit logLine(tr("[演示模式] $ %1").arg(command));
        emit flashFinished(true, tr("演示模式：检测命令校验完成"));
        return;
    }
    if (config.loaderPath.isEmpty() || !QFileInfo::exists(config.loaderPath)) {
        emit logLine(tr("[错误] 烧录器（djtgcfg）未配置，无法检测板卡。"));
        emit flashFinished(false, tr("检测失败：烧录器未配置"));
        return;
    }
    run(command, QDir::homePath(), tr("检测板卡"));
}

void FlashManager::run(const QString &command, const QString &workDir, const QString &taskName)
{
    m_busy = true;
    m_taskName = taskName;
    emit logLine(QString("[%1] $ %2").arg(taskName, command));

    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        const auto lines = QString::fromLocal8Bit(m_process->readAllStandardOutput())
                               .split('\n', Qt::SkipEmptyParts);
        for (const auto &line : lines)
            emit logLine(line.trimmed());
    });
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this](int code, QProcess::ExitStatus) {
        m_process->deleteLater();
        m_process = nullptr;
        m_busy = false;
        const bool ok = code == 0;
        emit flashFinished(ok, ok ? tr("%1 完成").arg(m_taskName)
                                  : tr("%1 失败（退出码 %2），请检查板卡连接与驱动后重试")
                                        .arg(m_taskName).arg(code));
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            emit logLine(tr("进程启动失败：%1").arg(m_process->errorString()));
            m_process->deleteLater();
            m_process = nullptr;
            m_busy = false;
            emit flashFinished(false, tr("%1 失败：进程无法启动").arg(m_taskName));
        }
    });
    if (!ProcessRunner::start(m_process, command, workDir)) {
        m_process->deleteLater();
        m_process = nullptr;
        m_busy = false;
        emit flashFinished(false, tr("%1 失败：命令为空").arg(taskName));
    }
}

void FlashManager::stop()
{
    if (m_process)
        m_process->kill();
}