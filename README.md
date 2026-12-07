# ISE(LTS)

BASYS2（Xilinx Spartan-3E：XC3S100E / XC3S250E-CP132）的 **Win11 / Linux 原生开发工具**，基于 Qt 6 构建桌面端，封装开源工具链完成「综合 → 布局布线 → 比特流生成 → 烧录」完整流程，替代已停止维护的 Xilinx ISE 14.7 与官方 15.52 GB 虚拟机方案。

## 界面预览

![ISE(LTS) 主界面：示例工程 blinky，演示模式构建日志](docs/screenshot-main.png)

## 项目背景

BASYS2 被大量高校数字逻辑课程使用，但只被 2013 年停更的 ISE 14.7 支持。本项目依托开源社区已验证的 Spartan-3E 开源实现流程（silinx-fpga，比特流与 ISE bitgen 逐字节一致），提供长期可维护的原生工具。

## 构建流程

```
Verilog 源码 ──► Yosys 综合 ──► JSON 网表 ──► nextpnr 布局布线 ──► 布线结果 + 时序/资源报告
                                                    │
                          .bit 比特流 ◄── silinx-fpga 位流写入器
                                                    │
                          BASYS2 板卡 ◄── openFPGALoader 烧录
```

## 阶段规划

| 阶段 | 内容 | 状态 |
| --- | --- | --- |
| M1 | Qt 桌面端骨架：工程管理、Verilog/UCF 编辑器、构建流水线封装、烧录入口、日志/报告面板、错误行跳转、演示模式 | ✅ 本仓库当前版本 |
| M2 | 工具链实测联调：安装 Yosys / nextpnr / silinx-fpga，打通真实比特流生成；openFPGALoader 实板烧录验证（首个技术里程碑） | 计划中 |
| M3 | MCP 服务与 AI Skill：供 AI Agent 调用构建 / 烧录 / 查询状态 | 计划中 |
| M4 | 时序报告可视化、资源占用图表、安装包发布（Win11 / Linux） | 计划中 |

详见 [docs/roadmap.md](docs/roadmap.md)。

## 功能特性（M1）

- **工程管理**：新建 / 打开工程（`.ilsproj` JSON 格式），管理 Verilog 源文件与 UCF 引脚约束，设置顶层模块，目标器件默认 BASYS2。
- **代码编辑**：Verilog / UCF 语法高亮、行号、当前行高亮、多标签编辑。
- **一键构建**（F5）：按「综合 → 布局布线 → 比特流」顺序调用外部工具链，实时流式日志，任一阶段失败即终止；工具路径与命令模板全部可配置。
- **烧录**（F7）：经 openFPGALoader 下载 `.bit` 到板卡，支持板卡检测。
- **日志与报告**：构建 / 烧录分离日志页；双击含 `文件:行号` 的错误日志行直接跳转源码；报告页展示布局布线输出的资源 / 时序报告。
- **演示模式**：未安装工具链时校验工程输入并打印将执行的完整命令，便于教学演示与界面验收。

## 编译

依赖：Qt 6.8+（Widgets）、CMake ≥ 3.21、Ninja、MinGW-w64（Windows）或 GCC/Clang（Linux）。

### Windows（MinGW）

```powershell
cmake -S . -B build -G Ninja -DCMAKE_PREFIX_PATH="$env:USERPROFILE/Qt/6.8.3/mingw_64" -DCMAKE_BUILD_TYPE=Release
cmake --build build
.\build\iselts.exe
```

或直接用脚本：`powershell -File scripts/build.ps1`

### Linux

```bash
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
./build/iselts
```

## 工具链配置

首次运行进入「工具 → 工具链设置」：

| 工具 | 用途 | 获取方式 |
| --- | --- | --- |
| Yosys | Verilog 综合 | [YosysHQ oss-cad-suite](https://github.com/YosysHQ/oss-cad-suite-build/releases) |
| nextpnr | 布局布线 | 同上（Spartan-3E 器件数据以 silinx 发布为准） |
| silinx-fpga | 比特流生成 | `npm install -g silinx-fpga`（Apache-2.0） |
| openFPGALoader | 烧录 | [openFPGALoader releases](https://github.com/trabucayre/openFPGALoader/releases) |

命令模板支持占位符 `{sources} {top} {device} {ucf} {netlist} {pnrout} {report} {bit}`，可按工具链实际 CLI 调整，无需改代码。

> 未安装工具链时可勾选「演示模式」跑通全流程界面演示；示例工程见 `examples/blinky`。

## 范围边界

本期支持 Verilog + BASYS2；不做仿真、HLS、VHDL、其他器件与云端协作（见需求文档业务范围）。

## 团队分工

| 成员 | 分工 |
| --- | --- |
| 彭进瑞 | Skill 设计、后端开发、仓库管理 |
| 李泊诚 | 前端开发、MCP 开发 |
| 张泽司 | silinx Web APP 软件分析、项目需求分析 |
| 雷丽 | 软件测试 |

## 许可

Apache-2.0。依赖的 silinx-fpga 工具链为 Apache-2.0（仅依赖工具链包，不复制 AGPL-3.0 的 Silinx IDE 代码）。

## 参考

1. Silinx: An Open, Browser-Based HDL Design Platform — https://arxiv.org/abs/2611.11741
2. An Open Implementation Flow for Spartan-3E/Spartan-6, Checked Byte for Byte Against ISE — https://arxiv.org/abs/2611.13008
3. silinx-fpga（npm）— https://www.npmjs.com/package/silinx-fpga