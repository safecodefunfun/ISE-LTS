#pragma once

#include <QString>
#include "ProjectManager.h"

// 增量构建缓存：对命令 + 器件 + 顶层 + 全部输入文件内容做 SHA-256 指纹，
// 存于 build/.iselts-build.json（GUI 与 MCP 共用格式）。
namespace BuildCache {

QString fingerprint(const ProjectData &project, const QString &command);
bool isUpToDate(const ProjectData &project, const QString &fingerprint);
void store(const ProjectData &project, const QString &fingerprint, const QString &command);

}