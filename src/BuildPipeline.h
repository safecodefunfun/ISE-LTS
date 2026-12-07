#pragma once

#include <QObject>
#include <QStringList>
#include "ProjectManager.h"
#include "ToolchainSettings.h"

class QProcess;

class BuildPipeline : public QObject
{
    Q_OBJECT
public:
    enum Stage { Synthesize, PlaceRoute, Bitstream, StageCount };

    explicit BuildPipeline(QObject *parent = nullptr);
    bool isRunning() const { return m_running; }

    void start(const ProjectData &project, const ToolchainConfig &config, bool force = false);
    void stop();

    static QString stageName(int stage);

signals:
    void logLine(const QString &line);
    void stageStarted(int stage, const QString &name);
    void stageFinished(int stage, bool ok);
    void buildFinished(bool ok, const QString &summary);

private slots:
    void onProcessOutput();
    void onProcessFinished(int exitCode);

private:
    void advanceStage(int next);
    void fail(const QString &reason);
    void finish(bool ok, const QString &summary);
    void log(const QString &line);
    void warnUnconstrainedPorts();
    void verifyPortsAgainstNetlist();
    QString expandTemplate(const QString &tpl) const;

    QProcess *m_process = nullptr;
    ProjectData m_project;
    ToolchainConfig m_config;
    QStringList m_logLines;
    QString m_command;
    QString m_fingerprint;
    int m_currentStage = -1;
    bool m_running = false;
    bool m_stopping = false;
    qint64 m_startMs = 0;
};