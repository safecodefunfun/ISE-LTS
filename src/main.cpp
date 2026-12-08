#include <QApplication>
#include <QDir>
#include <QIcon>
#include <QLockFile>
#include <QMessageBox>
#include "MainWindow.h"

int runSelfTest();

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setWindowIcon(QIcon(QStringLiteral(":/icons/appicon.svg")));
    app.setOrganizationName("ISE-LTS");
    app.setApplicationName("ISE-LTS");
    app.setApplicationVersion("0.8.0");
    const QStringList args = app.arguments();
    if (args.contains("--selftest"))
        return runSelfTest();

    // 单实例互斥：防止两个 GUI 实例同时抢占板卡
    QLockFile instanceLock(QDir::temp().filePath(QStringLiteral("iselts-gui.lock")));
    instanceLock.setStaleLockTime(30000);
    if (!instanceLock.tryLock(200)) {
        QMessageBox::warning(nullptr, QObject::tr("ISE(LTS)"),
            QObject::tr("已有 ISE(LTS) 实例正在运行。为避免两个实例同时抢占板卡，"
                        "本程序仅允许单实例，请在已打开的窗口中操作。"));
        return 0;
    }

    MainWindow w;
    w.show();
    if (args.size() > 1 && args.at(1).endsWith(".ilsproj", Qt::CaseInsensitive)) {
        if (w.openProjectFile(args.at(1))) {
            if (args.contains("--build"))
                w.startBuild();
            if (args.contains("--simulate"))
                w.startSimulation();
            if (args.contains("--flash"))
                w.flashBoard();
        }
    }
    if (args.contains("--detect"))
        w.detectBoard();
    return app.exec();
}