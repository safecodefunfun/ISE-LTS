# 开发路线图

## M1 — Qt 桌面端骨架（当前阶段，v0.1.0）

目标：不依赖真实工具链即可完整演示「工程 → 编辑 → 构建 → 烧录」的产品形态，为后续联调提供稳定壳层。

- [x] CMake + Qt6 Widgets 工程骨架，Win11 / Linux 双平台可编译
- [x] 工程管理：`.ilsproj` JSON 工程文件；新建（含模板 top.v / basys2.ucf）、打开、保存；源文件 / 约束文件增删；顶层模块设置；器件选择（xc3s250e-cp132-4 / xc3s100e-cp132）
- [x] 编辑器：Verilog / UCF 语法高亮、行号、当前行高亮、多标签、修改标记与保存提示
- [x] 构建流水线：三阶段顺序执行（QProcess），流式日志、失败即停、可中止；命令模板 + 占位符可配置
- [x] 烧录：djtgcfg（Digilent Adept）烧录 / 板卡检测，独立日志页
- [x] 信息反馈：阶段进度条、状态栏、报告页（读取 build/report.txt）、错误日志双击跳转源码行
- [x] 演示模式：无工具链环境下校验输入并打印将执行的命令
- [x] 示例工程 examples/blinky

验收：演示模式下示例工程可跑通全流程；缺工具 / 缺文件时给出明确中文错误提示。

## M2 — 工具链实测联调（首个技术里程碑）

- [x] 确认实际 CLI：silinx-fpga 0.6.0 为一体化流程（内置 Yosys/WASM 综合 + nextpnr 布局布线 + 时序 + 位流），无需单独安装 oss-cad-suite；默认命令模板已固化为 `silinx-fpga build {sources} --part {device} --top {top} --ucf {ucf} --out-dir {builddir} -o {bit}`
- [x] 示例工程生成真实 `.bit`：169,286 字节，应用内构建与命令行基准一致；时序约束全部满足（clk 最小周期 4.489 ns / 222.8 MHz，slack 15.511 ns），13 slices / 25 FF / 24 LUT
- [x] openFPGALoader 1.2.0 Windows 安装（MSYS2 ucrt64 包 + 运行库）；实板接入后确诊 **BASYS2 板载 USB 为 Atmel AT90USB2 + Adept 固件（非 FTDI）**，libftdi 通道不适用（控制传输 endpoint stall），与需求文档风险预判一致
- [x] 烧录后端切换为 Digilent Adept：安装官方 Runtime 2.30.4 + Utilities 2.7.1，`djtgcfg enum` 识别 Basys2-100（序列号 210155472172），`djtgcfg init` 读出 JTAG 链 XC3S100E + XCF02S
- [x] 报告展示：`<top>_stat.txt`（资源占用）+ `timing.txt`（时序）自动加载到报告页
- [x] 未验证特性防呆：silinx-fpga 位流写入器自带位数据库校验（日志输出 "every feature in the bit database"）
- [x] Windows npm `.cmd` shim 兼容（node + JS 直启）、`--build` 命令行构建参数
- [x] 实板烧录闭环：实板为 Basys2-100（XC3S100E），示例工程改按 `xc3s100e-cp132-4` 构建（72,738 字节，时序全满足），`djtgcfg prog -d Basys2 -i 0 -f top.bit` 烧录成功（Programming succeeded）；应用默认烧录/检测模板与自动检测已切换为 djtgcfg

## M3 — AI 集成

- [x] MCP 服务（`mcp/server.mjs`，stdio）：build_project / flash_bitstream / detect_board / get_report / get_build_status
- [x] 配套 AI Skill 文档（`skills/ise-lts/SKILL.md`）
- [x] Agent 驱动的构建闭环演示：`mcp/test-client.mjs` 经 MCP 构建示例工程 7.6 s 生成 72,738 字节比特流，status/report/detect 全部验证
- [x] 实板烧录闭环（与 M2 共用）：MCP `detect_board` 识别 Basys2-100 → `flash_bitstream` 烧录成功，全链路 MCP LOOP OK

## M4 — 体验与发布

- [ ] 时序关键路径可视化、资源占用图表
- [ ] 错误定位体验优化（面向初学者的解释）
- [ ] windeployqt / linuxdeploy 打包，GitHub Releases 发布
- [ ] VHDL 支持评估（后续版本）

## 风险跟踪

| 风险 | 对策 | 状态 |
| --- | --- | --- |
| Digilent USB 烧录兼容性 | 实板确诊板载 USB 非 FTDI，openFPGALoader 不适用；已回退 Digilent Adept（djtgcfg）并实板烧录成功 | ✅ 已解决 |
| 开源时序模型覆盖为 ISE 子集 | 特性白名单，未验证特性拒绝生成 | M2 |
| 学期工期有限 | 严守业务范围，先闭环后优化 | 持续 |