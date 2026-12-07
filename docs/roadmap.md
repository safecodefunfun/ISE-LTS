# 开发路线图

## M1 — Qt 桌面端骨架（当前阶段，v0.1.0）

目标：不依赖真实工具链即可完整演示「工程 → 编辑 → 构建 → 烧录」的产品形态，为后续联调提供稳定壳层。

- [x] CMake + Qt6 Widgets 工程骨架，Win11 / Linux 双平台可编译
- [x] 工程管理：`.ilsproj` JSON 工程文件；新建（含模板 top.v / basys2.ucf）、打开、保存；源文件 / 约束文件增删；顶层模块设置；器件选择（xc3s250e-cp132-4 / xc3s100e-cp132）
- [x] 编辑器：Verilog / UCF 语法高亮、行号、当前行高亮、多标签、修改标记与保存提示
- [x] 构建流水线：三阶段顺序执行（QProcess），流式日志、失败即停、可中止；命令模板 + 占位符可配置
- [x] 烧录：openFPGALoader 烧录 / 板卡检测，独立日志页
- [x] 信息反馈：阶段进度条、状态栏、报告页（读取 build/report.txt）、错误日志双击跳转源码行
- [x] 演示模式：无工具链环境下校验输入并打印将执行的命令
- [x] 示例工程 examples/blinky

验收：演示模式下示例工程可跑通全流程；缺工具 / 缺文件时给出明确中文错误提示。

## M2 — 工具链实测联调（首个技术里程碑）

- [ ] 安装 oss-cad-suite（Yosys + nextpnr）与 silinx-fpga，确认 Spartan-3E 实际 CLI 并固化默认命令模板
- [ ] 示例工程生成真实 `.bit`，与 ISE bitgen 基准对比
- [ ] openFPGALoader 在 Win11 / Linux 实板烧录验证（Digilent USB 协议兼容性实测；不通则回退 JTAG 下载线方案）
- [ ] 时序 / 资源报告解析为结构化数据
- [ ] 未验证特性拒绝生成比特流的防呆检查

## M3 — AI 集成

- [ ] MCP 服务：build / flash / status / report 工具
- [ ] 配套 AI Skill 文档
- [ ] Agent 驱动的构建-烧录闭环演示

## M4 — 体验与发布

- [ ] 时序关键路径可视化、资源占用图表
- [ ] 错误定位体验优化（面向初学者的解释）
- [ ] windeployqt / linuxdeploy 打包，GitHub Releases 发布
- [ ] VHDL 支持评估（后续版本）

## 风险跟踪

| 风险 | 对策 | 状态 |
| --- | --- | --- |
| Digilent USB 烧录兼容性 | M2 首项实测；回退 JTAG | 未开始 |
| 开源时序模型覆盖为 ISE 子集 | 特性白名单，未验证特性拒绝生成 | M2 |
| 学期工期有限 | 严守业务范围，先闭环后优化 | 持续 |