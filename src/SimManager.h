#pragma once

#include <QObject>
#include <functional>
#include "ProjectManager.h"
#include "VcdParser.h"

class QProcess;

class SimManager : public QObject
{
    Q_OBJECT
public:
    explicit SimManager(QObject *parent = nullptr);
    bool isBusy() const { return m_busy; }
    void simulate(const ProjectData &project, const QString &simulatorPath, const QString &ghdlPath, quint64 simTimeNs);
    void stop();

signals:
    void logLine(const QString &line);
    void simFinished(bool ok, const QString &summary);
    void waveformReady(const VcdData &data);

private:
    QString generateTestbench(const ProjectData &project, const QString &vcdPath, quint64 simTimeNs);
    void simulateVhdl(const ProjectData &project, const QString &ghdlPath, quint64 simTimeNs);
    void runGhdl(const QStringList &args, const QString &workDir, const QString &ghdlPath,
                 std::function<void(int)> onDone);
    void runCompile(const QString &iverilog, const QString &binDir, const QString &ivlDir,
                    const QStringList &sources, const QString &outVvp, const QString &workDir);
    void runVvp(const QString &vvp, const QString &binDir, const QString &vvpFile,
                const QString &vcdPath, const QString &workDir);
    QProcess *m_process = nullptr;
    bool m_busy = false;
    QString m_vcdPath;
    QString m_workDir;
};