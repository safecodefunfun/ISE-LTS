#pragma once

#include <QString>
#include <QVector>
#include <QPair>

struct VcdSignal {
    QString id;
    QString name;
    QString scope;
    int width = 1;
    QVector<QPair<quint64, QString>> changes;
};

struct VcdData {
    double timescalePs = 1;
    quint64 endTime = 0;
    QVector<VcdSignal> vars;
    bool valid = false;
};

namespace VcdParser {
VcdData parse(const QString &path, int maxChangesPerSignal = 200000);
}