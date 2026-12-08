#pragma once

#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

// BASYS2 板载资源引脚（数据来源：Digilent Basys2 Reference Manual §8 引脚表 + §7 Pmod 电路图）
struct BoardPin {
    QString pin;      // 封装引脚，如 "M5"
    QString resource; // 板载资源名，如 "LD0" / "SW3" / "AN2"
    QString group;    // CLK / LED / SW / BTN / 7SEG / VGA / PS2 / PMOD / USB
    QString dir;      // 板侧电气方向：in（输入器件）/ out（输出器件）/ io
};

// 一条 UCF LOC 约束（含源码位置，供双击跳转）
struct UcfLoc {
    QString net;     // 归一化小写，<i> 记法归一为 [i]
    QString display; // 原始网络名
    QString pin;     // 大写引脚
    QString file;
    int line = 0;
};

struct PinEntry {
    UcfLoc loc;
    QString resource; // 空 = 未知引脚
    QString group;
    QString status;   // ok / conflict / unknown / dir
    QString detail;
};

struct PinAnalysis {
    QList<PinEntry> entries;
    QStringList missing;                // 缺 LOC 的顶层端口（逐位展开）
    QHash<QString, QStringList> pinUsers; // 引脚 -> 占用网络名
    int conflicts = 0;
    int unknown = 0;
    int dirMismatch = 0;
};

namespace BoardPins {

const QList<BoardPin> &all();
const BoardPin *find(const QString &pin); // 大小写不敏感；nullptr = 非板载用户引脚
QString groupLabel(const QString &group);

// 逐行解析 UCF（支持 # 与 // 注释、跨行语句、<i> 总线记法），记录语句起始行号
QList<UcfLoc> parseUcf(const QStringList &files);

// 约束核对：引脚冲突 / 未知引脚 / 端口方向与板载器件方向不符 / 缺约束端口
PinAnalysis analyze(const QStringList &sources, const QStringList &constraints, const QString &top);
// 同上，但约束来自内存（可视化面板的待生成工作副本）
PinAnalysis analyzeLocs(const QStringList &sources, const QString &top, const QList<UcfLoc> &locs);

// 总线整组映射：LED / SW / BTN / 7SEG_SEG(CA..CG,DP) / 7SEG_AN(AN0..AN3)；其余返回空
QString busGroupFor(const QString &pin);
QStringList busGroupPins(const QString &groupKey);
bool dirCompatible(const QString &boardDir, const QString &portDir);

// 生成 UCF 文本：保留目标文件中非 LOC 语句与注释（如 PERIOD / IOSTANDARD），
// 追加按网络名排序的 LOC 块；preserveFrom 为空则只输出 LOC 块
QString generateUcfText(const QList<UcfLoc> &locs, const QString &preserveFrom);

}