#include "VcdParser.h"

#include <QFile>
#include <QHash>
#include <QRegularExpression>
#include <QTextStream>

namespace VcdParser {

VcdData parse(const QString &path, int maxChangesPerSignal)
{
    VcdData data;
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
        return data;
    QTextStream in(&f);

    QHash<QString, QVector<int>> idIndex;
    QStringList scopeStack;
    QString token;
    quint64 curTime = 0;
    bool headerDone = false;

    auto readToken = [&]() -> QString {
        while (!in.atEnd()) {
            const QChar c = in.read(1).at(0);
            if (c.isSpace()) {
                if (!token.isEmpty()) {
                    QString t = token;
                    token.clear();
                    return t;
                }
            } else {
                token.append(c);
            }
        }
        QString t = token;
        token.clear();
        return t;
    };

    while (!in.atEnd()) {
        const QString t = readToken();
        if (t.isEmpty())
            continue;
        if (t == "$end")
            continue;
        if (t == "$scope") {
            readToken();
            scopeStack << readToken();
            continue;
        }
        if (t == "$upscope") {
            if (!scopeStack.isEmpty())
                scopeStack.removeLast();
            continue;
        }
        if (t == "$var") {
            VcdSignal s;
            readToken();
            s.width = readToken().toInt();
            s.id = readToken();
            s.name = readToken();
            QString next = readToken();
            if (next != "$end") {
                s.name += next;
                readToken();
            }
            s.scope = scopeStack.join('.');
            idIndex[s.id].append(data.vars.size());
            data.vars.append(s);
            continue;
        }
        if (t == "$timescale") {
            QString acc;
            while (!in.atEnd()) {
                const QString x = readToken();
                if (x == "$end")
                    break;
                acc += x;
            }
            const QRegularExpression re("(\\d+)\\s*(fs|ps|ns|us|ms|s)");
            const auto mm = re.match(acc);
            if (mm.hasMatch()) {
                const quint64 n = mm.captured(1).toULongLong();
                const QString unit = mm.captured(2);
                const double mult = unit == "fs" ? 0.001 : unit == "ps" ? 1 : unit == "ns" ? 1000 : unit == "us" ? 1000000 : unit == "ms" ? 1000000000 : 1000000000000.0;
                data.timescalePs = double(n) * mult;
            }
            continue;
        }
        if (t == "$dumpvars" || t == "$dumpall" || t == "$dumpon" || t == "$dumpoff") {
            headerDone = true;
            continue;
        }
        if (t.startsWith("$")) {
            while (!in.atEnd()) {
                const QString x = readToken();
                if (x == "$end")
                    break;
            }
            continue;
        }
        if (t.startsWith('#')) {
            curTime = t.mid(1).toULongLong();
            data.endTime = qMax(data.endTime, curTime);
            headerDone = true;
            continue;
        }
        if (!headerDone)
            continue;
        if (t.startsWith('b') || t.startsWith('B')) {
            const QString val = t.mid(1);
            const QString id = readToken();
            auto it = idIndex.find(id);
            if (it != idIndex.end())
                for (int idx : it.value()) {
                    auto &sig = data.vars[idx];
                    if (sig.changes.size() < maxChangesPerSignal)
                        sig.changes.append({curTime, val});
                }
            continue;
        }
        if (t.startsWith('r') || t.startsWith('R')) {
            const QString val = t.mid(1);
            const QString id = readToken();
            auto it = idIndex.find(id);
            if (it != idIndex.end())
                for (int idx : it.value()) {
                    auto &sig = data.vars[idx];
                    if (sig.changes.size() < maxChangesPerSignal)
                        sig.changes.append({curTime, val});
                }
            continue;
        }
        if (t.size() >= 2 && (t[0] == '0' || t[0] == '1' || t[0] == 'x' || t[0] == 'X' || t[0] == 'z' || t[0] == 'Z')) {
            const QString id = t.mid(1);
            auto it = idIndex.find(id);
            if (it != idIndex.end())
                for (int idx : it.value()) {
                    auto &sig = data.vars[idx];
                    if (sig.changes.size() < maxChangesPerSignal)
                        sig.changes.append({curTime, QString(t[0])});
                }
            continue;
        }
    }
    data.valid = !data.vars.isEmpty();
    return data;
}

}