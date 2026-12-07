#include "ProcessRunner.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QProcess>
#include <QRegularExpression>
#include <QStandardPaths>

namespace ProcessRunner {

bool start(QProcess *process, const QString &command, const QString &workDir)
{
    const QStringList args = QProcess::splitCommand(command);
    if (args.isEmpty())
        return false;
    process->setWorkingDirectory(workDir);
    const QString program = args.first();

    if (program.endsWith(".cmd", Qt::CaseInsensitive) || program.endsWith(".bat", Qt::CaseInsensitive)) {
        QFile shim(program);
        if (shim.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QString text = QString::fromLocal8Bit(shim.readAll());
            static const QRegularExpression re("(node_modules[\\\\/][^\"\\r\\n]+?\\.js)");
            const auto m = re.match(text);
            if (m.hasMatch()) {
                const QDir shimDir = QFileInfo(program).absoluteDir();
                const QString script = shimDir.filePath(m.captured(1));
                QString node = shimDir.filePath("node.exe");
                if (!QFileInfo::exists(node))
                    node = QStandardPaths::findExecutable("node");
                if (QFileInfo::exists(script) && !node.isEmpty()) {
                    process->start(node, QStringList{script} + args.mid(1));
                    return true;
                }
            }
        }
        const QString bat = QDir::temp().filePath(
            QString("iselts-run-%1.bat").arg(QDateTime::currentMSecsSinceEpoch()));
        QFile f(bat);
        if (!f.open(QIODevice::WriteOnly | QIODevice::Text))
            return false;
        f.write(command.toLocal8Bit());
        f.close();
        QObject::connect(process, QOverload<int, QProcess::ExitStatus>::of(&QProcess::finished),
                         process, [bat](int, QProcess::ExitStatus) { QFile::remove(bat); });
        process->start("cmd.exe", {"/d", "/c", bat});
        return true;
    }

    process->start(program, args.mid(1));
    return true;
}

}