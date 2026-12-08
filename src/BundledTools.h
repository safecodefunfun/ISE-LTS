#pragma once
#include <QString>
#include <QStringList>

// 捆绑工具解析：发行包 tools/ 目录内置 Node.js + silinx-fpga / iverilog / GHDL / Adept 安装器。
// 解析优先级：用户已配置的有效路径 > 包内捆绑 > PATH / 常见安装位置。
namespace BundledTools {

// 捆绑工具根目录：<应用目录>/tools
QString rootDir();
// 返回第一个存在的路径（原生分隔符），都不存在返回空
QString firstExisting(const QStringList &candidates);

// 包内候选路径（纯拼接，不检查存在性，便于自检）
QString silinxIn(const QString &root);     // root/node/silinx-fpga.cmd
QString iverilogIn(const QString &root);   // root/iverilog/bin/iverilog.exe
QString ghdlIn(const QString &root);       // root/ghdl/bin/ghdl.exe
QString adeptDirIn(const QString &root);   // root/adept（Adept 安装器目录）

QString resolveSilinx(const QString &configured, const QString &root);
QString resolveIverilog(const QString &configured, const QString &root);
QString resolveGhdl(const QString &configured, const QString &root);
QString resolveLoader(const QString &configured);

}