#include <QApplication>
#include "MainWindow.h"

int main(int argc, char *argv[])
{
    QApplication app(argc, argv);
    app.setOrganizationName("ISE-LTS");
    app.setApplicationName("ISE-LTS");
    app.setApplicationVersion("0.5.0");
    MainWindow w;
    w.show();
    const QStringList args = app.arguments();
    if (args.size() > 1 && args.at(1).endsWith(".ilsproj", Qt::CaseInsensitive)) {
        if (w.openProjectFile(args.at(1))) {
            if (args.contains("--build"))
                w.startBuild();
            if (args.contains("--simulate"))
                w.startSimulation();
        }
    }
    return app.exec();
}