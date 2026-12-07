#pragma once

#include <QList>
#include <QSet>
#include <QString>
#include <QStringList>

// 顶层端口描述（LOC 检查 / 网表交叉核对共用）
struct VPort {
    QString name;
    QString direction;      // input / output / inout
    int hi = -1;
    int lo = 0;
    bool ranged = false;    // 声明了 [a:b]
    bool widthKnown = true; // 范围表达式可求值（含参数代入）
};

namespace VerilogPorts {

// 去掉 //、/* */ 注释与 (* *) 属性，保留字符串字面量
QString stripComments(const QString &src);

// 解析顶层模块端口：支持 ANSI / 非 ANSI 头、参数化位宽、继承方向。
// 解析失败返回空列表（调用方应回退到网表核对，而不是误报）。
QList<VPort> parseTopPorts(const QString &source, const QString &topModule);

// 汇总所有 UCF 中已约束 LOC 的网络名（小写；<i> 归一为 [i]；支持通配 [*]）
QSet<QString> constrainedNets(const QStringList &ucfFiles);

// 依据源码解析结果列出未约束 LOC 的端口（含总线逐位展开）
QStringList missingLocs(const QList<VPort> &ports, const QSet<QString> &constrained);

// 依据综合网表（Yosys JSON，权威端口列表）核对 LOC 覆盖；文件缺失返回空
QStringList missingLocsFromNetlist(const QString &netlistJsonPath, const QString &top,
                                   const QSet<QString> &constrained);

}