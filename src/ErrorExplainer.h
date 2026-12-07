#pragma once

#include <QString>

namespace ErrorExplainer {

// 构建失败解释：规则库 + paths.json 结构化时序核对；
// 规则全部未命中时输出通用兜底解释（不再只留退出码）。
QString explainBuild(const QString &log, const QString &buildDir = QString());
QString explainFlash(const QString &log);

}