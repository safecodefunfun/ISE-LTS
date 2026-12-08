#include "ErrorExplainer.h"

#include <QDir>
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QStringList>

namespace {

struct Rule {
    const char *pattern;
    const char *title;
    const char *advice;
};

QString block(const QString &title, const QString &advice)
{
    return QString("【%1】\n  原因：%2").arg(title, advice);
}

QStringList applyRules(const QString &log, const QList<Rule> &rules)
{
    QStringList blocks;
    for (const auto &rule : rules) {
        const QRegularExpression re(QString::fromUtf8(rule.pattern),
                                    QRegularExpression::CaseInsensitiveOption);
        if (re.match(log).hasMatch())
            blocks << block(QString::fromUtf8(rule.title), QString::fromUtf8(rule.advice));
    }
    return blocks;
}

// 从日志尾部提取最相关的错误行（兜底解释用）
QStringList keyErrorLines(const QString &log, int maxLines = 3)
{
    static const QRegularExpression errRe("error|fail|fatal|exception|cannot|unable|invalid",
                                          QRegularExpression::CaseInsensitiveOption);
    QStringList hits;
    const auto lines = log.split('\n', Qt::SkipEmptyParts);
    for (int i = lines.size() - 1; i >= 0 && hits.size() < maxLines; --i) {
        const QString line = lines[i].trimmed();
        if (line.isEmpty() || line.startsWith(QStringLiteral("===")) || line.startsWith('$'))
            continue;
        if (errRe.match(line).hasMatch())
            hits.prepend(line);
    }
    if (hits.isEmpty()) {
        for (int i = qMax(0, lines.size() - maxLines); i < lines.size(); ++i) {
            const QString line = lines[i].trimmed();
            if (!line.isEmpty())
                hits << line;
        }
    }
    return hits;
}

QString wrap(const QStringList &blocks)
{
    return "\n──── 错误解释（面向初学者）────\n" + blocks.join('\n') + '\n';
}

// 结构化时序核对：直接读 paths.json 的 slack 数值，不依赖工具链措辞
QString timingBlockFromPaths(const QString &buildDir)
{
    if (buildDir.isEmpty())
        return {};
    QFile f(QDir(buildDir).filePath("paths.json"));
    if (!f.open(QIODevice::ReadOnly))
        return {};
    const auto doc = QJsonDocument::fromJson(f.readAll());
    if (!doc.isObject())
        return {};
    double worst = 0;
    bool violated = false;
    const auto obj = doc.object();
    for (const auto &key : {QStringLiteral("pairs"), QStringLiteral("paths")}) {
        for (const auto &v : obj.value(key).toArray()) {
            const double slack = v.toObject().value("slack").toDouble();
            if (slack < 0) {
                violated = true;
                worst = qMin(worst, slack);
            }
        }
    }
    if (!violated)
        return {};
    return block(QStringLiteral("时序不满足"),
                 QStringLiteral("结构化时序数据（paths.json）显示最差裕量 %1 ns。"
                                "可降低时钟频率（放宽 UCF 中的 PERIOD 约束）、减少组合逻辑级数，"
                                "或在长路径中插入寄存器（流水线）。").arg(worst, 0, 'f', 3));
}

}

namespace ErrorExplainer {

QString explainBuild(const QString &log, const QString &buildDir)
{
    static const QList<Rule> rules = {
        {"syntax error", "Verilog 语法错误",
         "代码写法不符合 Verilog 语法。双击日志中带“文件:行号”的错误行跳转到出错位置，"
         "常见原因：漏写分号、begin/end 不配对、信号名拼写错误、模块端口声明格式不对。"},
        {"(module .* not found|unknown module|no such module|not part of the design)", "找不到模块",
         "例化了一个不存在或未加入工程的模块。检查模块名拼写，并确认对应 .v 文件已通过"
         "“文件 → 添加 Verilog 源文件”加入工程。"},
        {"(multiple definition|already declared|redefin)", "重复定义",
         "同一信号或模块被声明了多次。检查是否重复粘贴了代码，或多个源文件里定义了同名模块。"},
        {"(width mismatch|bit width|truncat)", "位宽不匹配",
         "赋值或运算两侧位宽不一致，高位会被截断。建议显式指定位宽，如 reg [7:0]，"
         "并确认拼接 {} 与截取 [n:m] 的写法。"},
        {"(unconstrained|no LOC|missing.*loc|not.*placed.*io)", "引脚约束缺失",
         "顶层端口没有在 UCF 中指定 LOC 引脚。打开 basys2.ucf，为每个顶层端口添加 "
         "NET \"信号名\" LOC = \"引脚号\";（引脚号见 BASYS2 手册）。"},
        {"(not met|slack.*-|negative slack|timing.*fail)", "时序不满足",
         "信号在一个时钟周期内跑不完关键路径。可降低时钟频率（放宽 UCF 中的 PERIOD 约束）、"
         "减少组合逻辑级数，或在长路径中插入寄存器（流水线）。"},
        {"(not in the bit database|unsupported.*feature|unsupported)", "使用了未验证特性",
         "开源工具链只支持经过逐字节校验的 Spartan-3E 特性子集。请改用常见写法"
         "（寄存器、LUT、进位链、IOB），避免原语直接例化。"},
        {"(unknown part|unsupported part|invalid part)", "器件型号不支持",
         "工程选择的目标器件不在工具链支持列表中。BASYS2 请选 xc3s100e-cp132-4 或 "
         "xc3s250e-cp132-4，且必须与实板型号一致。"},
        {"(enoent|spawn|not recognized|不是内部或外部命令|无法启动|未配置)", "工具链未就绪",
         "silinx-fpga 未安装或路径未配置。执行 npm install -g silinx-fpga，"
         "然后在“工具 → 工具链设置”中填写路径或点击“自动检测 PATH”。"},
    };
    QStringList blocks = applyRules(log, rules);

    const QString timing = timingBlockFromPaths(buildDir);
    if (!timing.isEmpty()) {
        bool hasTiming = false;
        for (const auto &b : blocks)
            hasTiming |= b.startsWith(QStringLiteral("【时序不满足】"));
        if (!hasTiming)
            blocks << timing;
    }

    if (blocks.isEmpty()) {
        QStringList detail;
        for (const auto &line : keyErrorLines(log))
            detail << "    > " + line;
        blocks << block(QStringLiteral("未识别的错误"),
                        QStringLiteral("工具链返回了规则库未覆盖的错误。关键日志：\n%1\n"
                                       "  排查建议：① 双击日志中带“文件:行号”的行定位源码；"
                                       "② 查看 build/build.log 完整日志；"
                                       "③ 复制首条 error 信息检索 silinx-fpga / Yosys / nextpnr 文档；"
                                       "④ 确认工具链版本（npm ls -g silinx-fpga）后重试。")
                            .arg(detail.join('\n')));
    }
    return wrap(blocks);
}

QString explainFlash(const QString &log)
{
    static const QList<Rule> rules = {
        {"(no devices found|found 0 device|device not found)", "未检测到板卡",
         "检查 USB 线是否连接（部分线仅供电不能传数据）、板卡电源开关是否打开；"
         "确认已安装 Digilent Adept Runtime 驱动，可在设备管理器看到 Digilent Adept USB Device。"},
        {"(器件不符|device mismatch)", "比特流与板卡器件不符",
         "烧录前预检发现比特流目标器件与板上 FPGA 不一致。Basys2-100 用 xc3s100e-cp132-4、"
         "Basys2-250 用 xc3s250e-cp132-4 重新构建后再烧录。"},
        {"(programming failed|configuration failed|done.*not|error.*program)", "烧录失败",
         "常见原因：比特流器件型号与实板不符（Basys2-100 用 xc3s100e，Basys2-250 用 xc3s250e）、"
         "烧录过程中触碰了板卡、USB 接触不良。重新构建匹配器件的比特流后再烧录。"},
        {"(erc=|dpcutil|adept.*error)", "Adept 通信错误",
         "Digilent 运行时通信异常。重新插拔 USB，或重装 Adept Runtime；"
         "确认没有其他程序（如 Adept 图形界面）同时占用板卡。"},
        {"(正被其他|占用)", "板卡被占用",
         "另一个 ISE-LTS 实例或 MCP 进程正在操作板卡。等待其烧录完成后重试；"
         "若确认无其他进程，可删除临时目录下的 iselts-board.lock 锁文件。"},
        {"(进程启动失败|进程无法启动)", "烧录器进程启动失败",
         "已找到 djtgcfg.exe 但无法运行（与“未找到”是两类问题）：可能被安全软件拦截、文件损坏，"
         "或 Adept Runtime 未装全。建议检查杀毒软件隔离区，或重装 Adept Runtime + Utilities 后直接重试，无需重启 ISE(LTS)。"},
        {"(enoent|spawn|not recognized|不是内部或外部命令|未配置|未安装|未找到 djtgcfg)", "未找到烧录器",
         "未找到 djtgcfg.exe（已搜索 PATH 与默认安装位置）。安装包方式会在安装向导中引导安装 Adept；"
         "便携版安装器在包内 tools/adept（先装 digilent-adept-runtime.exe，再装 digilent-adept-utilities.exe，需管理员权限）。"
         "安装完成后直接重试即可，无需重启 ISE(LTS)；也可在“工具 → 工具链设置”中手动指定路径。"},
    };
    QStringList blocks = applyRules(log, rules);
    if (blocks.isEmpty()) {
        QStringList detail;
        for (const auto &line : keyErrorLines(log))
            detail << "    > " + line;
        blocks << block(QStringLiteral("未识别的错误"),
                        QStringLiteral("烧录器返回了规则库未覆盖的错误。关键日志：\n%1\n"
                                       "  排查建议：① 重新插拔 USB 并确认板卡电源；"
                                       "② 运行 djtgcfg enum 确认板卡可被识别；"
                                       "③ 关闭其他可能占用板卡的程序（Adept 图形界面等）；"
                                       "④ 重装 Digilent Adept Runtime 后重试。")
                            .arg(detail.join('\n')));
    }
    return wrap(blocks);
}

}