#include "ErrorExplainer.h"

#include <QRegularExpression>
#include <QStringList>

namespace {

struct Rule {
    const char *pattern;
    const char *title;
    const char *advice;
};

QString applyRules(const QString &log, const QList<Rule> &rules)
{
    QStringList blocks;
    for (const auto &rule : rules) {
        const QRegularExpression re(QString::fromUtf8(rule.pattern),
                                    QRegularExpression::CaseInsensitiveOption);
        if (re.match(log).hasMatch()) {
            blocks << QString("【%1】\n  原因：%2")
                          .arg(QString::fromUtf8(rule.title), QString::fromUtf8(rule.advice));
        }
    }
    if (blocks.isEmpty())
        return {};
    return "\n──── 错误解释（面向初学者）────\n" + blocks.join('\n') + '\n';
}

}

namespace ErrorExplainer {

QString explainBuild(const QString &log)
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
    return applyRules(log, rules);
}

QString explainFlash(const QString &log)
{
    static const QList<Rule> rules = {
        {"(no devices found|found 0 device|device not found)", "未检测到板卡",
         "检查 USB 线是否连接（部分线仅供电不能传数据）、板卡电源开关是否打开；"
         "确认已安装 Digilent Adept Runtime 驱动，可在设备管理器看到 Digilent Adept USB Device。"},
        {"(programming failed|configuration failed|done.*not|error.*program)", "烧录失败",
         "常见原因：比特流器件型号与实板不符（Basys2-100 用 xc3s100e，Basys2-250 用 xc3s250e）、"
         "烧录过程中触碰了板卡、USB 接触不良。重新构建匹配器件的比特流后再烧录。"},
        {"(erc=|dpcutil|adept.*error)", "Adept 通信错误",
         "Digilent 运行时通信异常。重新插拔 USB，或重装 Adept Runtime；"
         "确认没有其他程序（如 Adept 图形界面）同时占用板卡。"},
        {"(enoent|spawn|not recognized|不是内部或外部命令|无法启动|未配置)", "烧录器未就绪",
         "djtgcfg 未安装或路径未配置。安装 Digilent Adept Runtime + Utilities，"
         "然后在“工具 → 工具链设置”中配置烧录器路径。"},
    };
    return applyRules(log, rules);
}

}