#include "BoardPins.h"
#include "VerilogPorts.h"

#include <QFile>
#include <QRegularExpression>

#include <algorithm>

namespace {

// Digilent Basys2 Reference Manual（Rev. 2016-04-08）§8 完整引脚表中的用户可用引脚。
// 灰色（GND/VDDO/NC/配置脚）不可用，不收录；USB 数据口为 Adept 数据通道，方向 io。
const QList<BoardPin> kPins = {
    {"B8", "MCLK", "CLK", "in"},   {"M6", "UCLK", "CLK", "in"},
    {"M5", "LD0", "LED", "out"},   {"M11", "LD1", "LED", "out"},
    {"P7", "LD2", "LED", "out"},   {"P6", "LD3", "LED", "out"},
    {"N5", "LD4", "LED", "out"},   {"N4", "LD5", "LED", "out"},
    {"P4", "LD6", "LED", "out"},   {"G1", "LD7", "LED", "out"},
    {"P11", "SW0", "SW", "in"},    {"L3", "SW1", "SW", "in"},
    {"K3", "SW2", "SW", "in"},     {"B4", "SW3", "SW", "in"},
    {"G3", "SW4", "SW", "in"},     {"F3", "SW5", "SW", "in"},
    {"E2", "SW6", "SW", "in"},     {"N3", "SW7", "SW", "in"},
    {"G12", "BTN0", "BTN", "in"},  {"C11", "BTN1", "BTN", "in"},
    {"M4", "BTN2", "BTN", "in"},   {"A7", "BTN3", "BTN", "in"},
    {"L14", "CA", "7SEG", "out"},  {"H12", "CB", "7SEG", "out"},
    {"N14", "CC", "7SEG", "out"},  {"N11", "CD", "7SEG", "out"},
    {"P12", "CE", "7SEG", "out"},  {"L13", "CF", "7SEG", "out"},
    {"M12", "CG", "7SEG", "out"},  {"N13", "DP", "7SEG", "out"},
    {"F12", "AN0", "7SEG", "out"}, {"J12", "AN1", "7SEG", "out"},
    {"M13", "AN2", "7SEG", "out"}, {"K14", "AN3", "7SEG", "out"},
    {"C14", "RED0", "VGA", "out"}, {"D13", "RED1", "VGA", "out"},
    {"F13", "RED2", "VGA", "out"}, {"F14", "GRN0", "VGA", "out"},
    {"G13", "GRN1", "VGA", "out"}, {"G14", "GRN2", "VGA", "out"},
    {"H13", "BLU1", "VGA", "out"}, {"J13", "BLU2", "VGA", "out"},
    {"J14", "HS", "VGA", "out"},   {"K13", "VS", "VGA", "out"},
    {"B1", "PS2C", "PS2", "io"},   {"C3", "PS2D", "PS2", "io"},
    {"B2", "JA1", "PMOD", "io"},   {"A3", "JA2", "PMOD", "io"},
    {"J3", "JA3", "PMOD", "io"},   {"B5", "JA4", "PMOD", "io"},
    {"C6", "JB1", "PMOD", "io"},   {"B6", "JB2", "PMOD", "io"},
    {"C5", "JB3", "PMOD", "io"},   {"B7", "JB4", "PMOD", "io"},
    {"A9", "JC1", "PMOD", "io"},   {"B9", "JC2", "PMOD", "io"},
    {"A10", "JC3", "PMOD", "io"},  {"C9", "JC4", "PMOD", "io"},
    {"C12", "JD1", "PMOD", "io"},  {"A13", "JD2", "PMOD", "io"},
    {"C13", "JD3", "PMOD", "io"},  {"D12", "JD4", "PMOD", "io"},
    {"N2", "DB0", "USB", "io"},    {"M2", "DB1", "USB", "io"},
    {"M1", "DB2", "USB", "io"},    {"L1", "DB3", "USB", "io"},
    {"L2", "DB4", "USB", "io"},    {"H2", "DB5", "USB", "io"},
    {"H1", "DB6", "USB", "io"},    {"H3", "DB7", "USB", "io"},
    {"F2", "ASTB", "USB", "io"},   {"F1", "DSTB", "USB", "io"},
    {"D2", "WAIT", "USB", "io"},   {"C2", "WRITE", "USB", "io"},
};

QString stripUcfComments(const QString &line)
{
    QString out = line;
    out.remove(QRegularExpression("#[^\\n]*"));
    out.remove(QRegularExpression("//[^\\n]*"));
    return out;
}

const QRegularExpression &ucfLocRe()
{
    static const QRegularExpression re(
        "NET\\s+\"?([^\"\\s;]+)\"?[^;]*?\\bLOC\\s*=\\s*\"?([A-Za-z][A-Za-z0-9]*)\"?",
        QRegularExpression::CaseInsensitiveOption);
    return re;
}

}

namespace BoardPins {

const QList<BoardPin> &all()
{
    return kPins;
}

const BoardPin *find(const QString &pin)
{
    const QString key = pin.trimmed().toUpper();
    for (const auto &p : kPins)
        if (p.pin == key)
            return &p;
    return nullptr;
}

QString groupLabel(const QString &group)
{
    if (group == "CLK") return QStringLiteral("时钟");
    if (group == "LED") return QStringLiteral("LED");
    if (group == "SW") return QStringLiteral("拨码开关");
    if (group == "BTN") return QStringLiteral("按键");
    if (group == "7SEG") return QStringLiteral("数码管");
    if (group == "VGA") return QStringLiteral("VGA");
    if (group == "PS2") return QStringLiteral("PS/2");
    if (group == "PMOD") return QStringLiteral("Pmod 扩展");
    if (group == "USB") return QStringLiteral("USB 数据口");
    return group;
}

QList<UcfLoc> parseUcf(const QStringList &files)
{
    QList<UcfLoc> out;
    const QRegularExpression &locRe = ucfLocRe();
    for (const auto &path : files) {
        QFile f(path);
        if (!f.open(QIODevice::ReadOnly | QIODevice::Text))
            continue;
        const QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
        QString stmt;
        int startLine = 0;
        for (int i = 0; i < lines.size(); ++i) {
            const QString clean = stripUcfComments(lines[i]);
            if (stmt.isEmpty()) {
                if (clean.trimmed().isEmpty())
                    continue;
                startLine = i + 1;
            }
            stmt += clean + ' ';
            if (!stmt.contains(';'))
                continue;
            const auto m = locRe.match(stmt);
            if (m.hasMatch()) {
                UcfLoc loc;
                loc.display = m.captured(1);
                loc.net = loc.display.toLower();
                loc.net.replace('<', '[').replace('>', ']');
                loc.pin = m.captured(2).toUpper();
                loc.file = path;
                loc.line = startLine;
                out.append(loc);
            }
            stmt.clear();
        }
    }
    return out;
}

PinAnalysis analyze(const QStringList &sources, const QStringList &constraints, const QString &top)
{
    return analyzeLocs(sources, top, parseUcf(constraints));
}

PinAnalysis analyzeLocs(const QStringList &sources, const QString &top, const QList<UcfLoc> &locs)
{
    PinAnalysis a;
    QString source;
    for (const auto &s : sources) {
        QFile f(s);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text))
            source += QString::fromUtf8(f.readAll()) + '\n';
    }
    const QList<VPort> ports = VerilogPorts::parseTopPorts(source, top);
    QSet<QString> netSet;
    for (const auto &loc : locs)
        netSet.insert(loc.net); // missingLocs 自行处理 [*] 通配
    a.missing = VerilogPorts::missingLocs(ports, netSet);

    QHash<QString, QString> dirByBase;
    for (const auto &p : ports)
        dirByBase.insert(p.name.toLower(), p.direction);

    for (const auto &loc : locs)
        a.pinUsers[loc.pin].append(loc.display);

    for (const auto &loc : locs) {
        PinEntry e;
        e.loc = loc;
        const BoardPin *bp = find(loc.pin);
        if (!bp) {
            e.status = "unknown";
            e.detail = QStringLiteral("引脚不在 BASYS2 CP132 用户引脚表中");
            ++a.unknown;
        } else {
            e.resource = bp->resource;
            e.group = bp->group;
            const QStringList users = a.pinUsers.value(loc.pin);
            if (users.size() > 1) {
                e.status = "conflict";
                e.detail = QStringLiteral("引脚被 %1 个网络共用：%2").arg(users.size()).arg(users.join(", "));
                ++a.conflicts;
            } else {
                const QString base = loc.net.section('[', 0, 0);
                const QString portDir = dirByBase.value(base);
                if (bp->dir == "in" && portDir == "output") {
                    e.status = "dir";
                    e.detail = QStringLiteral("端口为 output，但 %1 是输入器件").arg(bp->resource);
                    ++a.dirMismatch;
                } else if (bp->dir == "out" && portDir == "input") {
                    e.status = "dir";
                    e.detail = QStringLiteral("端口为 input，但 %1 是输出器件").arg(bp->resource);
                    ++a.dirMismatch;
                } else {
                    e.status = "ok";
                }
            }
        }
        a.entries.append(e);
    }
    return a;
}

QString busGroupFor(const QString &pin)
{
    const BoardPin *bp = find(pin);
    if (!bp)
        return QString();
    if (bp->group == "LED" || bp->group == "SW" || bp->group == "BTN")
        return bp->group;
    if (bp->group == "7SEG")
        return bp->resource.startsWith("AN") ? QStringLiteral("7SEG_AN") : QStringLiteral("7SEG_SEG");
    return QString();
}

QStringList busGroupPins(const QString &groupKey)
{
    QStringList pins;
    for (const auto &p : kPins)
        if (busGroupFor(p.pin) == groupKey)
            pins.append(p.pin);
    return pins;
}

bool dirCompatible(const QString &boardDir, const QString &portDir)
{
    if (boardDir == "io" || portDir == "inout")
        return true;
    QString b = boardDir; // 板侧 in/out 与端口 input/output 归一后比较
    if (b == "in") b = QStringLiteral("input");
    else if (b == "out") b = QStringLiteral("output");
    return b == portDir;
}

QString generateUcfText(const QList<UcfLoc> &locs, const QString &preserveFrom)
{
    QString out;
    if (!preserveFrom.isEmpty()) {
        QFile f(preserveFrom);
        if (f.open(QIODevice::ReadOnly | QIODevice::Text)) {
            const QStringList lines = QString::fromUtf8(f.readAll()).split('\n');
            QString raw, clean;
            for (const auto &line : lines) {
                const QString c = stripUcfComments(line);
                if (raw.isEmpty() && c.trimmed().isEmpty()) {
                    out += line + '\n'; // 注释与空行原样保留
                    continue;
                }
                raw += line + '\n';
                clean += c + ' ';
                if (!clean.contains(';'))
                    continue;
                if (!ucfLocRe().match(clean).hasMatch())
                    out += raw; // 非 LOC 语句（PERIOD / IOSTANDARD 等）保留
                raw.clear();
                clean.clear();
            }
            if (!raw.isEmpty() && !ucfLocRe().match(clean).hasMatch())
                out += raw;
        }
    }
    QList<UcfLoc> sorted = locs;
    std::sort(sorted.begin(), sorted.end(), [](const UcfLoc &a, const UcfLoc &b) {
        const QString ba = a.net.section('[', 0, 0), bb = b.net.section('[', 0, 0);
        if (ba != bb)
            return ba < bb;
        auto bit = [](const UcfLoc &l) {
            const QString s = l.net.section('[', 1);
            return s.startsWith('*') ? 1000000 : QString(s).remove(']').toInt();
        };
        return bit(a) < bit(b);
    });
    out += QStringLiteral("\n# ==== 由 ISE(LTS) 引脚约束可视化生成 ====\n");
    for (const auto &l : sorted)
        out += QStringLiteral("NET \"%1\" LOC = \"%2\";\n").arg(l.display, l.pin);
    return out;
}

}