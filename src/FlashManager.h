#pragma once

#include <QObject>
#include "ToolchainSettings.h"

class QProcess;

class FlashManager : public QObject
{
    Q_OBJECT
public:
    explicit FlashManager(QObject *parent = nullptr);
    bool isBusy() const { return m_busy; }

    void flash(const QString &bitFile, const QString &workDir, const ToolchainConfig &config);
    void flashPlatform(const QString &bitFile, const QString &workDir, const ToolchainConfig &config);
    void detectBoard(const ToolchainConfig &config);
    void stop();

signals:
    void logLine(const QString &line);
    void flashFinished(bool ok, const QString &summary);

private:
    void run(const QString &command, const QString &workDir, const QString &taskName, bool verify,
             const QString &loaderPath);
    bool preflight(const QString &bitFile, const QString &command, const ToolchainConfig &config);
    bool verifyIdcode(const QString &command, const QString &loaderPath);
    void unlock();

    QProcess *m_process = nullptr;
    bool m_busy = false;
    bool m_locked = false;
    QString m_taskName;
};