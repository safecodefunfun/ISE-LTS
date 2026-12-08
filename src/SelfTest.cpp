// ISE(LTS) 内置自检：iselts.exe --selftest
// 覆盖 M6 技术债修复的核心逻辑（端口解析 / 错误兜底 / 增量指纹 / MCS）。
#include "BuildCache.h"
#include "BoardPins.h"
#include "BundledTools.h"
#include "ErrorExplainer.h"
#include "McsGenerator.h"
#include "ToolchainSettings.h"
#include "VerilogPorts.h"

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <cstdio>

#ifdef Q_OS_WIN
#include <windows.h>
#endif

namespace {

int g_pass = 0, g_fail = 0;

void check(const char *name, bool ok, const QString &detail = QString())
{
    const QByteArray suffix = detail.isEmpty() ? QByteArray() : QByteArray("  — ") + detail.toUtf8();
    std::printf("%s  %s%s\n", ok ? "PASS" : "FAIL", name, suffix.constData());
    ok ? ++g_pass : ++g_fail;
}

void writeFile(const QString &path, const QByteArray &content)
{
    QFile f(path);
    f.open(QIODevice::WriteOnly | QIODevice::Truncate);
    f.write(content);
}

}

int runSelfTest()
{
#ifdef Q_OS_WIN
    if (AttachConsole(ATTACH_PARENT_PROCESS)) {
        std::freopen("CONOUT$", "w", stdout);
    }
#endif
    std::printf("=== ISE(LTS) selftest ===\n");

    // 1. ANSI 端口解析
    {
        const auto ports = VerilogPorts::parseTopPorts(
            "module top(input wire clk, input wire btn, output reg led);\nendmodule\n", "top");
        check("ANSI 端口解析", ports.size() == 3 && ports[0].name == "clk"
              && ports[2].direction == "output" && !ports[2].ranged);
    }
    // 2. 非 ANSI 头 + 参数化位宽
    {
        const auto ports = VerilogPorts::parseTopPorts(
            "module top(clk, data, q);\n"
            "  parameter W = 8;\n"
            "  input clk;\n"
            "  input [W-1:0] data;\n"
            "  output reg [W-1:0] q;\n"
            "endmodule\n", "top");
        bool ok = ports.size() == 3;
        if (ok)
            ok = ports[1].direction == "input" && ports[1].ranged && ports[1].widthKnown
              && ports[1].hi == 7 && ports[1].lo == 0
              && ports[2].direction == "output" && ports[2].hi == 7;
        check("非 ANSI 头 + 参数位宽", ok);
    }
    // 3. ANSI 方向/位宽继承
    {
        const auto ports = VerilogPorts::parseTopPorts(
            "module top(input wire [3:0] a, b, output c);\nendmodule\n", "top");
        check("ANSI 继承", ports.size() == 3 && ports[1].direction == "input"
              && ports[1].ranged && ports[1].hi == 3 && ports[2].direction == "output" && !ports[2].ranged);
    }
    // 4. 注释与属性剥离
    {
        const auto ports = VerilogPorts::parseTopPorts(
            "(* keep = \"true\" *) module top(input clk /* input fake */, output led); // input ghost\n"
            "endmodule\n", "top");
        check("注释/属性剥离", ports.size() == 2 && ports[0].name == "clk" && ports[1].name == "led");
    }
    // 5. UCF 约束集合：<i> 归一、通配、PERIOD 不计、多文件
    {
        QTemporaryDir tmp;
        const QString ucf1 = tmp.filePath("a.ucf"), ucf2 = tmp.filePath("b.ucf");
        writeFile(ucf1, "NET \"clk\" LOC = \"B8\";\nNET \"data<0>\" LOC = \"P1\";\nNET \"clk\" PERIOD = 20 ns;\n");
        writeFile(ucf2, "NET \"q[*]\" LOC = \"M5\";\n# NET \"ghost\" LOC = \"X1\";\n");
        const auto nets = VerilogPorts::constrainedNets({ucf1, ucf2});
        check("UCF 约束集合", nets.contains("clk") && nets.contains("data[0]")
              && nets.contains("q[*]") && !nets.contains("ghost"));
        QList<VPort> ports;
        VPort p; p.name = "data"; p.ranged = true; p.hi = 1; p.lo = 0; ports << p;
        VPort q; q.name = "q"; q.ranged = true; q.hi = 3; q.lo = 0; ports << q;
        const auto missing = VerilogPorts::missingLocs(ports, nets);
        check("总线逐位 LOC 核对", missing == QStringList{"data[1]"});
    }
    // 6. 网表权威核对
    {
        QTemporaryDir tmp;
        const QString json = tmp.filePath("top.json");
        writeFile(json, "{\"modules\":{\"top\":{\"ports\":{"
                        "\"clk\":{\"direction\":\"input\",\"bits\":[2]},"
                        "\"led\":{\"direction\":\"output\",\"bits\":[4,5]}}}}}");
        const QSet<QString> nets{"clk"};
        const auto missing = VerilogPorts::missingLocsFromNetlist(json, "top", nets);
        check("网表 LOC 核对", missing == QStringList({"led[0]", "led[1]"}));
    }
    // 7. 错误解释：已知规则 / 未知兜底 / 结构化时序
    {
        check("已知错误规则", ErrorExplainer::explainBuild("ERROR: syntax error near ';'").contains("Verilog 语法错误"));
        const QString unknown = ErrorExplainer::explainBuild("process exited with code 3\nweird failure xyz");
        check("未知错误兜底", unknown.contains("未识别的错误") && unknown.contains("weird failure xyz"));
        QTemporaryDir tmp;
        writeFile(tmp.filePath("paths.json"),
                  "{\"pairs\":[{\"from\":\"a\",\"to\":\"b\",\"slack\":-2.489}]}");
        const QString timing = ErrorExplainer::explainBuild("build failed somehow", tmp.path());
        check("结构化时序核对", timing.contains("时序不满足") && timing.contains("-2.489"));
        check("烧录未知兜底", ErrorExplainer::explainFlash("strange usb issue").contains("未识别的错误"));
    }
    // 8. 增量构建指纹
    {
        QTemporaryDir tmp;
        ProjectData p;
        p.dir = tmp.path();
        p.topModule = "top";
        p.device = "xc3s100e-cp132-4";
        p.sources = {tmp.filePath("top.v")};
        p.constraints = {tmp.filePath("a.ucf")};
        writeFile(p.sources[0], "module top; endmodule");
        writeFile(p.constraints[0], "NET \"clk\" LOC = \"B8\";");
        const QString f1 = BuildCache::fingerprint(p, "cmd");
        const QString f2 = BuildCache::fingerprint(p, "cmd");
        writeFile(p.sources[0], "module top; endmodule // changed");
        const QString f3 = BuildCache::fingerprint(p, "cmd");
        const QString f4 = BuildCache::fingerprint(p, "cmd2");
        check("增量指纹稳定性/敏感性", f1 == f2 && f1 != f3 && f1 != f4);
        check("无缓存时不跳过", !BuildCache::isUpToDate(p, f1));
        BuildCache::store(p, f3, "cmd");
        writeFile(QDir(p.buildDir()).filePath("top.bit"), "x");
        check("缓存命中判定", BuildCache::isUpToDate(p, f3) && !BuildCache::isUpToDate(p, f1));
    }
    // 9. bit 头解析 + MCS 生成
    {
        QByteArray bit;
        bit.append(QByteArray(13, '\0'));
        auto field = [&bit](char key, const QByteArray &val) {
            bit.append(key);
            bit.append(char(val.size() >> 8));
            bit.append(char(val.size() & 0xff));
            bit.append(val);
        };
        field('a', "top.ncd");
        field('b', "3s100ecp132");
        bit.append('e');
        const QByteArray payload(64, '\x55');
        bit.append(char(0)); bit.append(char(0)); bit.append(char(0)); bit.append(char(payload.size()));
        bit.append(payload);
        check("bit 器件字段解析", McsGenerator::bitPartName(bit) == "3s100ecp132");
        QTemporaryDir tmp;
        const QString path = tmp.filePath("top.bit");
        writeFile(path, bit);
        QString err;
        const QString mcs = McsGenerator::fromBitFile(path, &err);
        check("MCS 生成", mcs.startsWith(":020000040000FA") && mcs.trimmed().endsWith(":00000001FF"),
              err.isEmpty() ? QString("head=%1 tail=%2 len=%3").arg(mcs.left(14), mcs.trimmed().right(12)).arg(mcs.size()) : err);
        // 跨 64KB 边界：第二块扩展线性地址必须为 0x0001（大端 00 01）
        QByteArray bigPayload(0x10000 + 16, '\x55');
        QByteArray bigBit;
        bigBit.append(QByteArray(13, '\0'));
        bigBit.append('e');
        bigBit.append(char(0)); bigBit.append(char(1)); bigBit.append(char(0)); bigBit.append(char(0x10));
        bigBit.append(bigPayload);
        const QString bigPath = tmp.filePath("big.bit");
        writeFile(bigPath, bigBit);
        const QString bigMcs = McsGenerator::fromBitFile(bigPath, &err);
        check("MCS 跨 64KB 地址记录", bigMcs.contains(":020000040001F9"));
    }

    // 10. 引脚约束可视化：板卡引脚表 / UCF 行号解析 / 冲突与方向核对
    {
        const BoardPin *ld0 = BoardPins::find("m5");
        const BoardPin *btn2 = BoardPins::find("M4");
        const BoardPin *an2 = BoardPins::find("M13");
        const BoardPin *clk = BoardPins::find("B8");
        check("板卡引脚表", ld0 && ld0->resource == "LD0" && btn2 && btn2->resource == "BTN2"
              && an2 && an2->resource == "AN2" && clk && clk->group == "CLK"
              && BoardPins::all().size() >= 60 && !BoardPins::find("H14"));
        QTemporaryDir tmp;
        const QString ucf = tmp.filePath("a.ucf");
        writeFile(ucf, "# comment\nNET \"clk\" LOC = \"b8\";\n\nNET \"sw<1>\"\n  LOC = \"L3\";\n");
        const auto locs = BoardPins::parseUcf({ucf});
        check("UCF 行号与跨行解析", locs.size() == 2 && locs[0].net == "clk" && locs[0].pin == "B8"
              && locs[0].line == 2 && locs[1].net == "sw[1]" && locs[1].line == 4);
        const QString src = tmp.filePath("top.v");
        writeFile(src, "module top(input clk, input [1:0] sw, input btn, output led, output seg);\nendmodule\n");
        const QString bad = tmp.filePath("bad.ucf");
        writeFile(bad, "NET \"clk\" LOC = \"B8\";\nNET \"sw<0>\" LOC = \"P11\";\nNET \"sw<1>\" LOC = \"P11\";\n"
                       "NET \"led\" LOC = \"M5\";\nNET \"seg\" LOC = \"G12\";\nNET \"x\" LOC = \"Z9\";\n");
        const auto a = BoardPins::analyze({src}, {bad}, "top");
        check("引脚冲突/未知/方向核对", a.conflicts == 2 && a.unknown == 1 && a.dirMismatch == 1
              && a.missing == QStringList{"btn"} && a.entries.size() == 6);
    }

    // 11. UCF 生成（保留非 LOC 语句、回读一致）与整组映射 / 方向兼容
    {
        QTemporaryDir tmp2;
        const QString base = tmp2.filePath("base.ucf");
        writeFile(base, "# hdr\nNET \"clk\" LOC = \"B8\";\nNET \"clk\" PERIOD = 20 ns;\n");
        QList<UcfLoc> locs;
        UcfLoc a; a.net = "clk"; a.display = "clk"; a.pin = "B8"; locs << a;
        UcfLoc b; b.net = "led[0]"; b.display = "led<0>"; b.pin = "M5"; locs << b;
        const QString text = BoardPins::generateUcfText(locs, base);
        const QString gen = tmp2.filePath("gen.ucf");
        writeFile(gen, text.toUtf8());
        const auto back = BoardPins::parseUcf({gen});
        check("UCF 生成保留非 LOC 且回读一致", text.contains("PERIOD = 20 ns") && text.contains("# hdr")
              && back.size() == 2 && back[0].net == "clk" && back[1].net == "led[0]" && back[1].pin == "M5");
        check("整组映射与方向兼容", BoardPins::busGroupPins("LED") == QStringList({"M5", "M11", "P7", "P6", "N5", "N4", "P4", "G1"})
              && BoardPins::busGroupFor("K14") == "7SEG_AN" && BoardPins::busGroupFor("L14") == "7SEG_SEG"
              && !BoardPins::dirCompatible("in", "output") && BoardPins::dirCompatible("io", "output")
              && BoardPins::dirCompatible("out", "output") && BoardPins::dirCompatible("in", "input"));
    }

    // 12. 捆绑工具解析（发行包 tools/ 目录优先级）
    {
        QTemporaryDir tmp;
        const QString root = tmp.path() + QStringLiteral("/tools");
        QDir().mkpath(root + QStringLiteral("/node"));
        QDir().mkpath(root + QStringLiteral("/iverilog/bin"));
        QDir().mkpath(root + QStringLiteral("/ghdl/bin"));
        writeFile(root + QStringLiteral("/node/silinx-fpga.cmd"), "@echo off\r\n");
        writeFile(root + QStringLiteral("/iverilog/bin/iverilog.exe"), "x");
        writeFile(root + QStringLiteral("/ghdl/bin/ghdl.exe"), "x");
        check("捆绑工具解析",
              BundledTools::resolveSilinx(QString(), root) == QDir::toNativeSeparators(BundledTools::silinxIn(root))
              && BundledTools::resolveIverilog(QString(), root) == QDir::toNativeSeparators(BundledTools::iverilogIn(root))
              && BundledTools::resolveGhdl(QString(), root) == QDir::toNativeSeparators(BundledTools::ghdlIn(root)));
        const QString cfg = tmp.filePath("my-silinx.cmd");
        writeFile(cfg, "@echo off\r\n");
        check("已配置路径优先于捆绑", BundledTools::resolveSilinx(cfg, root) == cfg);
        check("无效配置回退捆绑",
              BundledTools::resolveSilinx(tmp.filePath("not-exist.cmd"), root)
                  == QDir::toNativeSeparators(BundledTools::silinxIn(root)));
        check("Adept 安装器目录", BundledTools::adeptDirIn(root) == root + QStringLiteral("/adept"));
    }

    // 13. 使用前刷新：失效路径重解析（运行期间新装工具无需重启），有效配置不动
    {
        QTemporaryDir tmp;
        const QString root = tmp.path() + QStringLiteral("/tools");
        QDir().mkpath(root + QStringLiteral("/node"));
        QDir().mkpath(root + QStringLiteral("/iverilog/bin"));
        QDir().mkpath(root + QStringLiteral("/ghdl/bin"));
        writeFile(root + QStringLiteral("/node/silinx-fpga.cmd"), "@echo off\r\n");
        writeFile(root + QStringLiteral("/iverilog/bin/iverilog.exe"), "x");
        writeFile(root + QStringLiteral("/ghdl/bin/ghdl.exe"), "x");
        ToolchainConfig rc;
        rc.silinxPath = root + QStringLiteral("/node/gone.cmd"); // 曾有效、现已失效
        rc.refreshMissing(root);
        check("失效路径使用时重解析",
              rc.silinxPath == QDir::toNativeSeparators(BundledTools::silinxIn(root))
                  && rc.simulatorPath == QDir::toNativeSeparators(BundledTools::iverilogIn(root))
                  && rc.ghdlPath == QDir::toNativeSeparators(BundledTools::ghdlIn(root)),
              rc.silinxPath);
        const QString cfg = tmp.filePath("my-tool.cmd");
        writeFile(cfg, "@echo off\r\n");
        ToolchainConfig keep;
        keep.silinxPath = cfg;
        keep.refreshMissing(root);
        check("刷新不改动有效配置", keep.silinxPath == cfg);
        const QString notFound = ErrorExplainer::explainFlash(
            QStringLiteral("[错误] 未找到 djtgcfg.exe（已搜索 PATH 与默认安装位置）"));
        const QString startFail = ErrorExplainer::explainFlash(
            QStringLiteral("[错误] 找到烧录器但进程启动失败：Unknown error"));
        check("烧录错误区分缺失与启动失败",
              notFound.contains(QStringLiteral("未找到烧录器"))
                  && !notFound.contains(QStringLiteral("烧录器进程启动失败"))
                  && startFail.contains(QStringLiteral("烧录器进程启动失败"))
                  && !startFail.contains(QStringLiteral("未找到烧录器")));
    }

    std::printf("=== selftest: %d PASS / %d FAIL ===\n", g_pass, g_fail);
    return g_fail ? 1 : 0;
}