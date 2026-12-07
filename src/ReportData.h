#pragma once

#include <QList>
#include <QString>

struct CellStat {
    QString name;
    int count = 0;
};

struct Utilization {
    QString resource;
    int used = 0;
    int total = 0;
    double percent() const { return total > 0 ? 100.0 * used / total : 0.0; }
};

struct PathStage {
    QString kind;
    QString inst;
    QString pin;
    QString site;
    QString net;
    double delay = 0;
    double arrival = 0;
};

struct TimingPath {
    QString label;
    QString clock;
    double required = 0;
    double delay = 0;
    double slack = 0;
    bool half = false;
    QList<PathStage> stages;
};

struct TimingSummary {
    bool valid = false;
    QString clockName;
    double constraintNs = 0;
    double minPeriodNs = 0;
    double maxFreqMhz = 0;
    double setupSlackNs = 0;
    double holdSlackNs = 0;
    bool setupMet = false;
    bool holdMet = false;
};

struct ReportData {
    QList<CellStat> cells;
    QList<Utilization> utilization;
    QList<TimingPath> paths;
    TimingSummary timing;
    QString rawStat;
    QString rawTiming;

    static ReportData load(const QString &buildDir, const QString &top);
};