#include "FlashManager.h"
#include "BoardLock.h"
#include "BundledTools.h"
#include "McsGenerator.h"
#include "ProcessRunner.h"

#include <QDir>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QSaveFile>

namespace {

// 同步执行 djtgcfg 子命令（init / loop），用于预检与校验。
// started 区分「进程没能启动」与「启动后退出码非 0」两类失败。
bool runSync(const QString &program, const QStringList &args, QString *output, int timeoutMs = 15000,
             bool *started = nullptr)
{
    QProcess p;
    p.setProcessChannelMode(QProcess::MergedChannels);
    p.start(program, args);
    if (!p.waitForStarted(5000)) {
        if (started)
            *started = false;
        return false;
    }
    if (started)
        *started = true;
    if (!p.waitForFinished(timeoutMs)) {
        p.kill();
        p.waitForFinished(3000);
        return false;
    }
    if (output)
        *output = QString::fromLocal8Bit(p.readAllStandardOutput());
    return p.exitCode() == 0;
}

QString loaderArg(const QString &command, const QString &flag, const QString &fallback)
{
    const QRegularExpression re(QString("(?:^|\\s)%1\\s+(\\S+)").arg(QRegularExpression::escape(flag)));
    const auto m = re.match(command);
    return m.hasMatch() ? m.captured(1) : fallback;
}

// 烧录器缺失时的引导：优先指向随包附带的 Adept 安装器
QString loaderMissingHint()
{
    const QString adept = BundledTools::adeptDirIn(BundledTools::rootDir());
    if (QFileInfo::exists(adept + QStringLiteral("/digilent-adept-runtime.exe")))
        return QObject::tr("安装 Digilent Adept 后即可烧录：安装程序已随包附带，位于 %1"
                           "（先安装 digilent-adept-runtime.exe，再安装 digilent-adept-utilities.exe，需管理员权限）。"
                           "安装完成后直接重试即可，无需重启 ISE(LTS)。")
                     .arg(QDir::toNativeSeparators(adept));
    return QObject::tr("请安装 Digilent Adept Runtime + Utilities（或在“工具 → 工具链设置”中指定烧录器路径）。"
                       "安装完成后直接重试即可，无需重启 ISE(LTS)。");
}

}

FlashManager::FlashManager(QObject *parent) : QObject(parent) {}

void FlashManager::unlock()
{
    if (m_locked) {
        BoardLock::release();
        m_locked = false;
    }
}

bool FlashManager::preflight(const QString &bitFile, const QString &command, const ToolchainConfig &config)
{
    QFile f(bitFile);
    if (!f.open(QIODevice::ReadOnly))
        return true;
    const QString part = McsGenerator::bitPartName(f.readAll()).toLower();
    if (part.isEmpty()) {
        emit logLine(tr("[预检] 无法解析比特流器件字段，跳过器件匹配预检"));
        return true;
    }
    const QString dev = loaderArg(command, "-d", QStringLiteral("Basys2"));
    QString out;
    bool started = false;
    if (!runSync(config.loaderPath, {"init", "-d", dev}, &out, 15000, &started)) {
        if (!started)
            emit logLine(tr("[预检] 烧录器进程启动失败（找到了 djtgcfg 但无法运行，可能被安全软件拦截或 Adept Runtime 未装全）"));
        else
            emit logLine(tr("[预检] JTAG 链初始化失败（板卡未连接或被占用）：\n%1").arg(out.trimmed()));
        return false;
    }
    const QRegularExpression re("Device\\s+0:\\s*(\\S+)");
    const auto m = re.match(out);
    if (!m.hasMatch()) {
        emit logLine(tr("[预检] 无法解析 JTAG 链器件列表，跳过器件匹配预检"));
        return true;
    }
    QString chain = m.captured(1).toLower();
    if (chain.startsWith(QStringLiteral("xc")))
        chain.remove(0, 2);
    if (!part.startsWith(chain)) {
        emit logLine(tr("[错误] 器件不符：比特流目标 %1，板上 FPGA 为 %2。请按实板器件重新构建后再烧录（本次未执行烧录）。")
                         .arg(part, m.captured(1)));
        return false;
    }
    emit logLine(tr("[预检] 器件匹配：比特流 %1 ↔ 板上 %2").arg(part, m.captured(1)));
    return true;
}

bool FlashManager::verifyIdcode(const QString &command, const QString &loaderPath)
{
    const QString dev = loaderArg(command, "-d", QStringLiteral("Basys2"));
    const QString idx = loaderArg(command, "-i", QStringLiteral("0"));
    QString out;
    const bool ok = runSync(loaderPath, {"loop", "-d", dev, "-i", idx, "-c", "100"}, &out, 20000)
                  && out.contains("successfully looped");
    if (ok)
        emit logLine(tr("[校验] IDCODE 回读 100 次通过，JTAG 链完好（djtgcfg 不支持位流读回，校验为器件级）。"));
    else
        emit logLine(tr("[校验] 烧录后 IDCODE 回读失败：\n%1").arg(out.trimmed()));
    return ok;
}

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
        emit logLine(tr("[错误] 未找到 djtgcfg.exe（已搜索 PATH 与默认安装位置）。%1").arg(loaderMissingHint()));
        emit flashFinished(false, tr("烧录失败：未找到 djtgcfg.exe"));
        return;
    }
    QString err;
    if (!BoardLock::tryAcquire(&err)) {
        emit logLine(tr("[错误] %1").arg(err));
        emit flashFinished(false, tr("烧录失败：板卡被占用"));
        return;
    }
    m_locked = true;
    if (!preflight(bitFile, command, config)) {
        unlock();
        emit flashFinished(false, tr("烧录失败：预检未通过"));
        return;
    }
    run(command, workDir, tr("烧录"), true, config.loaderPath);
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
        emit logLine(tr("[错误] 未找到 djtgcfg.exe（已搜索 PATH 与默认安装位置）。%1").arg(loaderMissingHint()));
        emit flashFinished(false, tr("Flash 烧录失败：未找到 djtgcfg.exe"));
        return;
    }
    if (!BoardLock::tryAcquire(&err)) {
        emit logLine(tr("[错误] %1").arg(err));
        emit flashFinished(false, tr("Flash 烧录失败：板卡被占用"));
        return;
    }
    m_locked = true;
    if (!preflight(bitFile, command, config)) {
        unlock();
        emit flashFinished(false, tr("Flash 烧录失败：预检未通过"));
        return;
    }
    run(command, workDir, tr("Flash 烧录"), true, config.loaderPath);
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
        emit logLine(tr("[错误] 未找到 djtgcfg.exe，无法检测板卡。%1").arg(loaderMissingHint()));
        emit flashFinished(false, tr("检测失败：未找到 djtgcfg.exe"));
        return;
    }
    QString err;
    if (!BoardLock::tryAcquire(&err)) {
        emit logLine(tr("[错误] %1").arg(err));
        emit flashFinished(false, tr("检测失败：板卡被占用"));
        return;
    }
    m_locked = true;
    run(command, QDir::homePath(), tr("检测板卡"), false, config.loaderPath);
}

void FlashManager::run(const QString &command, const QString &workDir, const QString &taskName, bool verify,
                       const QString &loaderPath)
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
            this, [this, command, verify, loaderPath](int code, QProcess::ExitStatus) {
        m_process->deleteLater();
        m_process = nullptr;
        m_busy = false;
        bool ok = code == 0;
        QString failReason;
        if (ok && verify && !verifyIdcode(command, loaderPath)) {
            ok = false;
            failReason = tr("%1 后校验失败（IDCODE 回读未通过）").arg(m_taskName);
        }
        unlock();
        emit flashFinished(ok, ok ? tr("%1 完成").arg(m_taskName)
                                  : failReason.isEmpty()
                                        ? tr("%1 失败（退出码 %2），请检查板卡连接与驱动后重试")
                                              .arg(m_taskName).arg(code)
                                        : failReason);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            emit logLine(tr("[错误] 找到烧录器但进程启动失败：%1（可能被安全软件拦截、文件损坏或 Adept Runtime 未装全）")
                             .arg(m_process->errorString()));
            m_process->deleteLater();
            m_process = nullptr;
            m_busy = false;
            unlock();
            emit flashFinished(false, tr("%1 失败：烧录器进程无法启动（非路径缺失）").arg(m_taskName));
        }
    });
    if (!ProcessRunner::start(m_process, command, workDir)) {
        m_process->deleteLater();
        m_process = nullptr;
        m_busy = false;
        unlock();
        emit flashFinished(false, tr("%1 失败：命令为空").arg(taskName));
    }
}

void FlashManager::stop()
{
    if (m_process)
        m_process->kill();
}