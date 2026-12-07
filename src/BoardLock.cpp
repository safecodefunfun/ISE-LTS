#include "BoardLock.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>

namespace BoardLock {

QString lockPath()
{
    return QDir::temp().filePath(QStringLiteral("iselts-board.lock"));
}

bool tryAcquire(QString *err)
{
    const QString path = lockPath();
    for (int attempt = 0; attempt < 2; ++attempt) {
        QFile f(path);
        if (f.open(QIODevice::WriteOnly | QIODevice::NewOnly)) {
            const QJsonObject o{{"pid", qint64(QCoreApplication::applicationPid())},
                                {"owner", QStringLiteral("iselts-gui")},
                                {"time", QDateTime::currentMSecsSinceEpoch()}};
            f.write(QJsonDocument(o).toJson(QJsonDocument::Compact));
            f.close();
            return true;
        }
        QFile ex(path);
        if (!ex.open(QIODevice::ReadOnly))
            continue; // 锁刚好被释放，重试
        const auto doc = QJsonDocument::fromJson(ex.readAll());
        ex.close();
        const qint64 t = doc.object().value("time").toVariant().toLongLong();
        if (t > 0 && QDateTime::currentMSecsSinceEpoch() - t > 120000) {
            QFile::remove(path); // 陈旧锁（持有者崩溃残留）
            continue;
        }
        break;
    }
    if (err)
        *err = QStringLiteral("板卡正被其他 ISE-LTS 实例或 MCP 进程占用（锁文件 %1），请稍后重试")
                   .arg(QDir::toNativeSeparators(path));
    return false;
}

void release()
{
    QFile f(lockPath());
    if (!f.open(QIODevice::ReadOnly))
        return;
    const auto o = QJsonDocument::fromJson(f.readAll()).object();
    f.close();
    if (o.value("pid").toVariant().toLongLong() == QCoreApplication::applicationPid())
        QFile::remove(lockPath());
}

}