#pragma once

#include <QString>
class QProcess;

namespace ProcessRunner {
bool start(QProcess *process, const QString &command, const QString &workDir);
}