#pragma once

#include <QString>

namespace ErrorExplainer {

QString explainBuild(const QString &log);
QString explainFlash(const QString &log);

}