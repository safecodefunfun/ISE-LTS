#include "BuildCache.h"

#include <QCryptographicHash>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>

namespace {

QString cachePath(const ProjectData &p)
{
    return QDir(p.buildDir()).filePath(QStringLiteral(".iselts-build.json"));
}

QString bitPath(const ProjectData &p)
{
    return QDir(p.buildDir()).filePath(p.topModule + QStringLiteral(".bit"));
}

}

namespace BuildCache {

QString fingerprint(const ProjectData &project, const QString &command)
{
    QCryptographicHash h(QCryptographicHash::Sha256);
    h.addData(command.toUtf8());
    h.addData(project.device.toUtf8());
    h.addData(project.topModule.toUtf8());
    for (const auto &path : project.sources + project.constraints) {
        h.addData(path.toUtf8());
        QFile f(path);
        if (f.open(QIODevice::ReadOnly))
            h.addData(f.readAll());
        else
            h.addData("<missing>");
    }
    return QString::fromLatin1(h.result().toHex());
}

bool isUpToDate(const ProjectData &project, const QString &fingerprint)
{
    QFile f(cachePath(project));
    if (!f.open(QIODevice::ReadOnly))
        return false;
    const auto o = QJsonDocument::fromJson(f.readAll()).object();
    return o.value("fingerprint").toString() == fingerprint && QFileInfo::exists(bitPath(project));
}

void store(const ProjectData &project, const QString &fingerprint, const QString &command)
{
    QDir().mkpath(project.buildDir());
    QFile f(cachePath(project));
    if (!f.open(QIODevice::WriteOnly | QIODevice::Truncate))
        return;
    const QJsonObject o{{"fingerprint", fingerprint},
                        {"command", command},
                        {"bit", bitPath(project)},
                        {"builtAt", QDateTime::currentDateTimeUtc().toString(Qt::ISODate)}};
    f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
}

}