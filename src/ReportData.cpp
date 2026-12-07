#include "ReportData.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>

#include <algorithm>

namespace {

QString readText(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return {};
    return QString::fromUtf8(f.readAll());
}

QList<CellStat> parseCells(const QString &stat)
{
    QList<CellStat> cells;
    static const QRegularExpression re("^\\s*(\\d+)\\s+([A-Z][A-Z0-9_]*)\\s*$");
    for (const auto &line : stat.split('\n')) {
        const auto m = re.match(line);
        if (m.hasMatch())
            cells.append({m.captured(2), m.captured(1).toInt()});
    }
    std::sort(cells.begin(), cells.end(), [](const CellStat &a, const CellStat &b) {
        return a.count != b.count ? a.count > b.count : a.name < b.name;
    });
    return cells;
}

QList<Utilization> parseUtilization(const QString &log)
{
    QList<Utilization> out;
    static const QRegularExpression re("Number of (.+?):\\s*(\\d+) out of (\\d+)");
    auto it = re.globalMatch(log);
    while (it.hasNext()) {
        const auto m = it.next();
        Utilization u;
        u.resource = m.captured(1).trimmed();
        u.used = m.captured(2).toInt();
        u.total = m.captured(3).toInt();
        out.append(u);
    }
    return out;
}

TimingPath parsePath(const QJsonObject &obj, const QString &label)
{
    TimingPath p;
    p.label = label;
    p.clock = obj.value("clock").toString();
    p.required = obj.value("required").toDouble();
    p.delay = obj.value("delay").toDouble();
    p.slack = obj.value("slack").toDouble();
    p.half = obj.value("half").toBool();
    for (const auto &v : obj.value("stages").toArray()) {
        const auto s = v.toObject();
        PathStage st;
        st.kind = s.value("kind").toString();
        st.inst = s.value("inst").toString();
        st.pin = s.value("pin").toString();
        st.site = s.value("site").toString();
        st.net = s.value("net").toString();
        st.delay = s.value("delay").toDouble();
        st.arrival = s.value("arrival").toDouble();
        p.stages.append(st);
    }
    return p;
}

QList<TimingPath> parsePaths(const QString &json)
{
    QList<TimingPath> paths;
    const auto doc = QJsonDocument::fromJson(json.toUtf8());
    if (!doc.isObject())
        return paths;
    const auto obj = doc.object();
    for (const auto &v : obj.value("pairs").toArray()) {
        const auto p = v.toObject();
        const QString label = QString("%1 → %2").arg(p.value("from").toString(), p.value("to").toString());
        paths.append(parsePath(p, label));
    }
    for (const auto &v : obj.value("paths").toArray()) {
        const auto p = v.toObject();
        const QString port = p.value("port").toString();
        if (port.isEmpty())
            continue;
        paths.append(parsePath(p, QString("端口 %1").arg(port)));
    }
    std::sort(paths.begin(), paths.end(), [](const TimingPath &a, const TimingPath &b) {
        return a.slack < b.slack;
    });
    return paths;
}

TimingSummary parseTiming(const QString &text)
{
    TimingSummary t;
    static const QRegularExpression constraintRe(
        "constraint PERIOD ([\\d.]+) ns on (\\w+): (NOT MET|met|not met) \\(period ([\\d.]+) ns, slack ([-\\d.]+) ns\\)");
    static const QRegularExpression clockRe("clock (\\w+): minimum period ([\\d.]+) ns \\(([\\d.]+) MHz\\)");
    static const QRegularExpression holdRe("hold, clock (\\w+): (NOT MET|met|not met), worst slack ([-\\d.]+) ns");
    const auto c = constraintRe.match(text);
    if (c.hasMatch()) {
        t.valid = true;
        t.constraintNs = c.captured(1).toDouble();
        t.clockName = c.captured(2);
        t.setupMet = c.captured(3) == "met";
        t.setupSlackNs = c.captured(5).toDouble();
    }
    const auto k = clockRe.match(text);
    if (k.hasMatch()) {
        t.valid = true;
        t.minPeriodNs = k.captured(2).toDouble();
        t.maxFreqMhz = k.captured(3).toDouble();
        if (t.clockName.isEmpty())
            t.clockName = k.captured(1);
    }
    const auto h = holdRe.match(text);
    if (h.hasMatch()) {
        t.holdMet = h.captured(2) == "met";
        t.holdSlackNs = h.captured(3).toDouble();
    }
    return t;
}

}

ReportData ReportData::load(const QString &buildDir, const QString &top)
{
    ReportData d;
    const QDir dir(buildDir);
    d.rawStat = readText(dir.filePath(top + "_stat.txt"));
    d.rawTiming = readText(dir.filePath("timing.txt"));
    d.cells = parseCells(d.rawStat);
    d.utilization = parseUtilization(readText(dir.filePath("build.log")));
    d.paths = parsePaths(readText(dir.filePath("paths.json")));
    d.timing = parseTiming(d.rawTiming);
    return d;
}