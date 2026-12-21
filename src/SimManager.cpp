#include "SimManager.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFutureWatcher>
#include <QProcess>
#include <QProcessEnvironment>
#include <QRegularExpression>
#include <QSaveFile>
#include <QtConcurrent>

SimManager::SimManager(QObject *parent) : QObject(parent) {}

static QString findMingwBin()
{
    const QString home = QDir::homePath();
    const QString appDir = QCoreApplication::applicationDirPath();
    const QStringList candidates = {
        appDir + "/tools/iverilog/bin", // 发行包捆绑目录（打包时已放入 MinGW 运行库）
        appDir,                         // 便携版 exe 旁（windeployqt --compiler-runtime）
        home + "/Qt/Tools/mingw1310_64/bin",
        home + "/Qt/Tools/mingw1120_64/bin",
    };
    for (const auto &c : candidates)
        if (QFileInfo::exists(c + "/libgcc_s_seh-1.dll"))
            return c;
    return QString();
}

QString SimManager::generateTestbench(const ProjectData &project, const QString &vcdPath, quint64 simTimeNs)
{
    QString source;
    for (const auto &s : project.sources) {
        QFile f(s);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            source += QString::fromUtf8(f.readAll()) + "\n";
    }
    const QRegularExpression moduleRe(
        QString("module\\s+%1\\s*\\(([^;]*?)\\)\\s*;").arg(QRegularExpression::escape(project.topModule)),
        QRegularExpression::DotMatchesEverythingOption);
    const auto m = moduleRe.match(source);

    struct Port { QString name; int hi = -1; int lo = 0; QString dir; };
    QVector<Port> ports;
    if (m.hasMatch()) {
        const QRegularExpression nameRe("(\\w+)\\s*$");
        for (const auto &chunk : m.captured(1).split(',')) {
            const QString c = chunk.trimmed();
            const auto nm = nameRe.match(c);
            if (!nm.hasMatch())
                continue;
            Port p;
            p.name = nm.captured(1);
            if (c.contains("output")) p.dir = "output";
            else if (c.contains("inout")) p.dir = "inout";
            else p.dir = "input";
            const QRegularExpression rangeRe("\\[(\\d+):(\\d+)\\]");
            auto range = rangeRe.match(c);
            if (!range.hasMatch()) {
                const QRegularExpression declRe(
                    QString("(?:input|output|inout)[^;]*?\\[(\\d+):(\\d+)\\][^;]*?\\b%1\\b").arg(p.name));
                range = declRe.match(source);
            }
            if (range.hasMatch()) {
                p.hi = range.captured(1).toInt();
                p.lo = range.captured(2).toInt();
            }
            ports.append(p);
        }
    }

    QString tb;
    tb += "`timescale 1ns/1ps\nmodule tb;\n";
    QString clkName;
    for (const auto &p : ports) {
        const QString range = p.hi >= 0 ? QString("[%1:%2] ").arg(p.hi).arg(p.lo) : QString();
        if (p.dir == "input") {
            tb += QString("  reg %1%2 = 0;\n").arg(range, p.name);
            if (p.name.contains("clk", Qt::CaseInsensitive) || p.name.contains("clock", Qt::CaseInsensitive))
                clkName = p.name;
        } else {
            tb += QString("  wire %1%2;\n").arg(range, p.name);
        }
    }
    tb += QString("  %1 uut(").arg(project.topModule);
    QStringList conns;
    for (const auto &p : ports)
        conns << QString(".%1(%1)").arg(p.name);
    tb += conns.join(", ") + ");\n";
    if (!clkName.isEmpty())
        tb += QString("  always #10 %1 = ~%1;\n").arg(clkName);
    tb += "  initial begin\n";
    tb += QString("    $dumpfile(\"%1\");\n").arg(QString(vcdPath).replace('\\', '/'));
    tb += "    $dumpvars(0, tb);\n";
    tb += QString("    #%1;\n").arg(simTimeNs);
    tb += "    $display(\"SIM_DONE\");\n    $finish;\n  end\nendmodule\n";
    return tb;
}

void SimManager::simulate(const ProjectData &project, const QString &simulatorPath, const QString &ghdlPath, quint64 simTimeNs)
{
    if (m_busy)
        return;
    bool hasVhdl = false;
    for (const auto &s : project.sources)
        if (s.endsWith(".vhd", Qt::CaseInsensitive) || s.endsWith(".vhdl", Qt::CaseInsensitive))
            hasVhdl = true;
    if (hasVhdl) {
        simulateVhdl(project, ghdlPath, simTimeNs);
        return;
    }
    if (simulatorPath.isEmpty() || !QFileInfo::exists(simulatorPath)) {
        emit logLine(tr("[错误] 仿真器（iverilog）未配置。请在“工具 → 工具链设置”中指定 iverilog.exe 路径。"));
        emit simFinished(false, tr("仿真失败：仿真器未配置"));
        return;
    }
    if (project.sources.isEmpty()) {
        emit simFinished(false, tr("仿真失败：工程内没有源文件"));
        return;
    }
    const QFileInfo simInfo(simulatorPath);
    const QString binDir = simInfo.absolutePath();
    const QString ivlDir = binDir + "/../lib/ivl";
    const QString vvp = binDir + "/vvp.exe";
    if (!QFileInfo::exists(vvp)) {
        emit simFinished(false, tr("仿真失败：找不到 vvp.exe（%1）").arg(vvp));
        return;
    }
    QDir().mkpath(project.buildDir());
    m_workDir = project.buildDir();
    m_vcdPath = project.buildDir() + "/sim.vcd";
    const QString tbPath = project.buildDir() + "/tb_auto.v";
    const QString vvpPath = project.buildDir() + "/sim.vvp";

    const QString tb = generateTestbench(project, m_vcdPath, simTimeNs);
    QSaveFile out(tbPath);
    if (!out.open(QIODevice::WriteOnly) || out.write(tb.toUtf8()) < 0 || !out.commit()) {
        emit simFinished(false, tr("仿真失败：无法写入 testbench"));
        return;
    }
    emit logLine(tr("[仿真] 已生成 testbench：%1（仿真时长 %2 ns）").arg(tbPath).arg(simTimeNs));

    QStringList sources;
    sources << tbPath;
    for (const auto &s : project.sources)
        sources << QDir::toNativeSeparators(s);
    QFile::remove(m_vcdPath);
    runCompile(simulatorPath, binDir, ivlDir, sources, vvpPath, m_workDir);
}

void SimManager::runCompile(const QString &iverilog, const QString &binDir, const QString &ivlDir,
                            const QStringList &sources, const QString &outVvp, const QString &workDir)
{
    m_busy = true;
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->setWorkingDirectory(binDir);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString mingw = findMingwBin();
    env.insert("PATH", binDir + (mingw.isEmpty() ? "" : ";" + mingw) + ";" + env.value("PATH"));
    m_process->setProcessEnvironment(env);

    QStringList args;
    args << "-B" << QDir::toNativeSeparators(ivlDir) << "-o" << QDir::toNativeSeparators(outVvp);
    for (const auto &s : sources)
        args << s;
    emit logLine(QString("[仿真] $ iverilog %1").arg(args.join(' ')));

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        const auto lines = QString::fromLocal8Bit(m_process->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
        for (const auto &l : lines)
            emit logLine(l.trimmed());
    });
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [=](int code, QProcess::ExitStatus) {
        m_process->deleteLater();
        m_process = nullptr;
        if (code != 0) {
            m_busy = false;
            emit simFinished(false, tr("仿真编译失败（退出码 %1）").arg(code));
            return;
        }
        const QString vvp = binDir + "/vvp.exe";
        runVvp(vvp, binDir, outVvp, m_vcdPath, workDir);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_process->deleteLater();
            m_process = nullptr;
            m_busy = false;
            emit simFinished(false, tr("仿真失败：iverilog 无法启动"));
        }
    });
    m_process->start(iverilog, args);
}

void SimManager::runVvp(const QString &vvp, const QString &binDir, const QString &vvpFile,
                        const QString &vcdPath, const QString &workDir)
{
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->setWorkingDirectory(binDir);
    QProcessEnvironment env = QProcessEnvironment::systemEnvironment();
    const QString mingw = findMingwBin();
    env.insert("PATH", binDir + (mingw.isEmpty() ? "" : ";" + mingw) + ";" + env.value("PATH"));
    m_process->setProcessEnvironment(env);
    emit logLine(QString("[仿真] $ vvp %1").arg(QDir::toNativeSeparators(vvpFile)));

    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        const auto lines = QString::fromLocal8Bit(m_process->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
        for (const auto &l : lines)
            emit logLine(l.trimmed());
    });
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [=](int code, QProcess::ExitStatus) {
        m_process->deleteLater();
        m_process = nullptr;
        m_busy = false;
        if (code != 0) {
            emit simFinished(false, tr("仿真运行失败（退出码 %1）").arg(code));
            return;
        }
        if (!QFileInfo::exists(vcdPath)) {
            emit simFinished(false, tr("仿真完成但未生成波形文件"));
            return;
        }
        auto *watcher = new QFutureWatcher<VcdData>(this);
        connect(watcher, &QFutureWatcher<VcdData>::finished, this, [this, watcher]() {
            const VcdData data = watcher->result();
            watcher->deleteLater();
            emit waveformReady(data);
            emit simFinished(true, tr("仿真完成：%1 个信号，时长 %2")
                             .arg(data.vars.size()).arg(data.endTime));
        });
        watcher->setFuture(QtConcurrent::run([vcdPath]() {
            return VcdParser::parse(vcdPath);
        }));
    });
    connect(m_process, &QProcess::errorOccurred, this, [this](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_process->deleteLater();
            m_process = nullptr;
            m_busy = false;
            emit simFinished(false, tr("仿真失败：vvp 无法启动"));
        }
    });
    m_process->start(vvp, {QDir::toNativeSeparators(vvpFile)});
}

void SimManager::runGhdl(const QStringList &args, const QString &workDir, const QString &ghdlPath,
                         std::function<void(int)> onDone)
{
    m_process = new QProcess(this);
    m_process->setProcessChannelMode(QProcess::MergedChannels);
    m_process->setWorkingDirectory(workDir);
    emit logLine(QString("[VHDL] $ ghdl %1").arg(args.join(' ')));
    connect(m_process, &QProcess::readyReadStandardOutput, this, [this] {
        const auto lines = QString::fromLocal8Bit(m_process->readAllStandardOutput()).split('\n', Qt::SkipEmptyParts);
        for (const auto &l : lines)
            emit logLine(l.trimmed());
    });
    connect(m_process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
            this, [this, onDone](int code, QProcess::ExitStatus) {
        m_process->deleteLater();
        m_process = nullptr;
        onDone(code);
    });
    connect(m_process, &QProcess::errorOccurred, this, [this, onDone](QProcess::ProcessError e) {
        if (e == QProcess::FailedToStart) {
            m_process->deleteLater();
            m_process = nullptr;
            onDone(-1);
        }
    });
    m_process->start(ghdlPath, args);
}

void SimManager::simulateVhdl(const ProjectData &project, const QString &ghdlPath, quint64 simTimeNs)
{
    if (ghdlPath.isEmpty() || !QFileInfo::exists(ghdlPath)) {
        emit logLine(tr("[错误] VHDL 仿真器（GHDL）未配置。请在“工具 → 工具链设置”中指定 ghdl.exe 路径。"));
        emit simFinished(false, tr("VHDL 仿真失败：GHDL 未配置"));
        return;
    }
    QDir().mkpath(project.buildDir());
    m_workDir = project.buildDir();
    m_vcdPath = project.buildDir() + "/sim.vcd";
    QFile::remove(m_vcdPath);
    m_busy = true;

    QStringList vhdSources;
    for (const auto &s : project.sources)
        if (s.endsWith(".vhd", Qt::CaseInsensitive) || s.endsWith(".vhdl", Qt::CaseInsensitive))
            vhdSources << QDir::toNativeSeparators(s);

    emit logLine(tr("[VHDL] 分析 %1 个源文件，顶层实体 %2").arg(vhdSources.size()).arg(project.topModule));
    QStringList analyzeArgs;
    analyzeArgs << "-a" << "--std=08" << vhdSources;
    runGhdl(analyzeArgs, m_workDir, ghdlPath, [=](int code) {
        if (code != 0) {
            m_busy = false;
            emit simFinished(false, tr("VHDL 分析失败（退出码 %1）").arg(code));
            return;
        }
        runGhdl({"-e", "--std=08", project.topModule}, m_workDir, ghdlPath, [=](int code2) {
            if (code2 != 0) {
                m_busy = false;
                emit simFinished(false, tr("VHDL elaboration 失败（退出码 %1）").arg(code2));
                return;
            }
            const QString stopTime = QString("%1ns").arg(simTimeNs);
            runGhdl({"-r", "--std=08", project.topModule, "--vcd=" + m_vcdPath, "--stop-time=" + stopTime},
                    m_workDir, ghdlPath, [=](int code3) {
                m_busy = false;
                if (code3 != 0 || !QFileInfo::exists(m_vcdPath)) {
                    emit simFinished(false, tr("VHDL 仿真运行失败（退出码 %1）").arg(code3));
                    return;
                }
                auto *watcher = new QFutureWatcher<VcdData>(this);
                connect(watcher, &QFutureWatcher<VcdData>::finished, this, [this, watcher]() {
                    const VcdData data = watcher->result();
                    watcher->deleteLater();
                    emit waveformReady(data);
                    emit simFinished(true, tr("VHDL 仿真完成：%1 个信号").arg(data.vars.size()));
                });
                watcher->setFuture(QtConcurrent::run([vcdPath = m_vcdPath]() {
                    return VcdParser::parse(vcdPath);
                }));
            });
        });
    });
}

void SimManager::stop()
{
    if (m_process)
        m_process->kill();
}