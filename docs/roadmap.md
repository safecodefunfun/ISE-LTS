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

## M4 — 体验与发布（v0.4.0）

- [x] 报告可视化：时序指标卡（最大频率 / 最小周期 / 建立保持裕量）+ 器件资源占用条形图（解析构建日志 `Number of X: n out of m`）+ 综合单元统计表（解析 `<top>_stat.txt`）
- [x] 关键路径分析：解析 `paths.json` 结构化时序数据，路径按裕量升序选择，延迟分布色条图（时钟输出/连线/逻辑/建立保持分色 + 约束标记线）+ 逐段延迟明细表
- [x] 错误解释优化：构建/烧录失败时自动附加面向初学者的中文原因与修复建议（语法错误、模块缺失、位宽、引脚约束、时序、器件型号、工具链/板卡就绪等 13 类规则）
- [x] 视图菜单（工程/输出面板开关）、输出面板最小高度、构建日志落盘 `build/build.log`
- [x] windeployqt 打包：`scripts/package-win.ps1` 生成免安装便携版 zip（15.4 MB，含 Qt 运行库与示例工程），已验证脱离 Qt 环境独立运行
- [x] GitHub Releases 发布 v0.4.0（Windows 便携版）；Linux 打包脚本 `scripts/package-linux.sh`（ldd 收集运行库 + xcb 插件 + 启动器）
- [x] VHDL 支持评估：silinx-fpga 的 WASM 工具链仅含 Yosys read_verilog 前端，VHDL 需 GHDL/Yosys 插件（原生编译），与纯 npm 免安装路线冲突；结论：本期不做，列入后续版本评估（需引入原生 Yosys+GHDL 或独立 VHDL 综合前端）

## M5 — 功能层补全（v0.5.0）

- [x] 平台 Flash 持久化烧录：`McsGenerator` 解析 .bit 载荷生成 Intel-MCS（含扩展线性地址记录），`djtgcfg prog -d Basys2 -i 1 -f <mcs>` 烧写 XCF02S；GUI F8 入口 + MCP `flash_bitstream index=1` 自动转换；实板烧录成功（Erase/Programming succeeded），断电后按 PROG 键从 Flash 加载
- [x] Verilog 仿真：集成 Icarus Verilog（MSYS2 mingw64 包，修正 conf 内 `/mingw64` 硬编码路径；驱动前缀查询依赖 cwd=bin，SimManager 以 bin 目录为工作目录规避）；按顶层端口自动生成 testbench；`VcdParser` + `WaveformWidget`（QPainter 自绘数字波形/总线，滚轮缩放、拖动平移）；修复 VCD 时间标度解析（支持 fs/ps/ns/us/ms/s，GHDL 用 1 fs）与同 id 多信号共享变化
- [x] VHDL 仿真：集成 GHDL 6.1.0 mcode 便携版，分析→elaborate→运行→VCD；工程允许 .vhd/.vhdl 源文件；VHDL 综合仍不在本期（WASM 仅 Verilog 前端）
- [x] 编辑器增强：QCompleter 关键字+信号补全；9 种代码模板菜单；构建前 begin/end·module·case·括号配平结构检查
- [x] UI 功能：最近工程列表（8 条，QSettings 持久化）、多 UCF 自动合并（build/merged.ucf）、深色主题（Fusion + QPalette，持久化）
- [x] MCP `simulate_project`：Verilog 自动 testbench / VHDL 走 GHDL，返回 VCD 路径；`loadProject` 约束检查下放至 build_project（仿真无需 UCF）

## M6 — 技术债偿还（v0.6.0）

- [x] 消除脆弱正则解析：新增 `VerilogPorts` 词法级端口解析器（ANSI / 非 ANSI 头、参数化位宽求值、方向/位宽继承、注释与属性剥离），构建前 LOC 检查覆盖全部 UCF（含 `<i>` 总线记法与 `[*]` 通配）；构建后再用综合网表 `<top>.json` 做权威端口核对兜底。MCP `simulate_project` 的 testbench 生成同步换用同逻辑 JS 解析器
- [x] 错误解释加固：`ErrorExplainer` 增加 `paths.json` 结构化时序核对（直接读 slack 数值，不依赖工具链措辞）；规则全部未命中时输出通用兜底解释块（关键错误行 + 排查建议），不再只留退出码
- [x] 多实例互斥：GUI 单实例锁（QLockFile）；GUI 与 MCP 共用跨进程板卡锁文件协议（`%TEMP%/iselts-board.lock`，陈旧锁 120 s 自动清理），烧录 / 检测全程持锁，杜绝两进程抢板卡
- [x] 烧录校验：烧录前解析 `.bit` 头部器件字段与 JTAG 链实板器件比对（不符直接拦截，不执行烧录）；烧录后 `djtgcfg loop` IDCODE 回读 100 次校验。边界如实记录：djtgcfg 不支持位流读回，校验为器件级
- [x] 增量构建：源文件 / UCF / 器件 / 顶层 / 命令做 SHA-256 指纹缓存（`build/.iselts-build.json`，GUI 与 MCP 共用），输入未变且产物存在时跳过构建；GUI Ctrl+F5 强制重建、MCP `force=true`
- [x] 顺带修复（自检暴露）：MCS 类型 04 记录构造 bug（`QByteArray{char,char}` 误匹配 (size, fill) 构造导致记录体残缺）与扩展线性地址字节序（改为 Intel 标准大端），实板平台 Flash 重新验证通过；`build.log` 落盘补全警告与摘要行
- [x] 工具栏图标化：7 枚自绘 SVG 图标（新建/打开/构建/强制重建/停止/烧录/平台 Flash），工具栏纯图标 + 悬停提示，深浅主题验证；Qt 依赖补充 qtsvg archive（SVG 图标引擎）
- [x] 应用图标：自绘矢量「芯片承载数字方波」（`resources/appicon.svg` + 小尺寸变体），多尺寸 ICO 编入 exe 与安装包快捷方式，窗口图标同步
- [x] 波形视图拖拽修复：补 `mouseReleaseEvent` 复位拖拽态、仅左键启动拖拽，松手后平移不再黏鼠标（像素级验证）
- [x] 分平台正式分发：Windows Inno Setup 安装包（`scripts/installer.iss` + `package-win-installer.ps1`，静默装/卸验证）；Linux AppImage（`scripts/package-linux-appimage.sh`，linuxdeploy + qt 插件捆绑 Qt，Ubuntu 22.04 / Qt 6.2 构建，自检 17/17）；源码兼容 Qt 6.2+（`QMenu::addAction` 6.3 重载改显式 QAction）

## 测试记录（v0.6.0）

M6 冒烟套件 `mcp/test-m6.mjs`（12/12 通过）：

| 用例 | 场景 | 结果 |
| --- | --- | --- |
| M6-1 | 增量缓存（命中 / force 绕过 / 源码变化失效） | 4/4 通过 |
| M6-2 | 非 ANSI 头 + 参数位宽仿真（testbench 位宽正确） | 2/2 通过 |
| M6-3 | 板卡锁占用时烧录 / 检测拒绝 | 2/2 通过 |
| M6-4 | 实板烧录：器件预检 + IDCODE 回读 100 次 | 通过 |
| M6-5 | 器件不符（250E→100E 板）预检拦截，未执行烧录 | 通过 |
| M6-6 | 平台 Flash（新 MCS 字节序）实板烧录 + Intel 标准地址记录 | 2/2 通过 |

C++ 内置自检 `iselts.exe --selftest`（17/17 通过）：端口解析 4 例、UCF 约束集合 / 总线逐位 / 网表核对 3 例、错误解释 4 例、增量指纹 3 例、bit 头 / MCS 3 例。

GUI 端到端：非 ANSI 工程构建前警告与网表核对均正确列出 `cnt[0..3]`；二次构建命中增量跳过；第二实例被单实例锁拦截。

回归：`test-suite.mjs --no-flash` 9/9、`test-m5.mjs` 5/5（含实板平台 Flash）。

## 测试记录（v0.5.0）

M5 冒烟套件 `mcp/test-m5.mjs`（5/5 通过）：

| 用例 | 场景 | 结果 |
| --- | --- | --- |
| M5-1 | simulate_project 工具注册 | 已注册 |
| M5-2 | Verilog 仿真（blinky） | 生成 sim.vcd |
| M5-3 | VHDL 仿真（vhdl_counter） | 生成 sim.vcd（language=vhdl） |
| M5-4 | 平台 Flash 烧录（index=1） | Programming succeeded，target=platform-flash |
| M5-5 | MCS 文件生成 | top.mcs 存在 |

回归：`test-suite.mjs --no-flash` 9/9 通过（实板 2 例由 M5 冒烟与 M4 记录覆盖）；GUI 仿真波形经截图验证（Verilog 时钟边沿、VHDL 总线波形、时间轴标度正确）。

## 测试记录（v0.4.0，11 例 MCP 套件 + GUI 验证）

`mcp/test-suite.mjs` 可复跑（`node test-suite.mjs [--no-flash]`），11/11 通过：

| 用例 | 场景 | 结果 |
| --- | --- | --- |
| T1 | 基线时序设计（blinky） | 构建成功，72,738 B，时序满足 |
| T2 | 纯组合逻辑 4 位加法器（无时钟约束） | 构建成功，报告页正确处理无约束情形 |
| T3 | PWM 呼吸灯 | 构建成功，时序满足 |
| T4 | 时序违例（PERIOD 2 ns） | 违例被检出，报告页建立裕量红卡 -2.489 ns |
| T5 | 语法错误（漏分号） | 构建拒绝 + 中文错误解释 |
| T6 | 缺失模块 | 构建拒绝 + 「找不到模块」解释 |
| T7 | 缺引脚 LOC | 工具链静默随机分配（特征记录）；应用构建前输出 [警告] |
| T8 | 不支持器件 | 构建拒绝 |
| T9 | 板卡检测 | Basys2-100 识别正常 |
| T10 | 实板烧录 PWM | Programming succeeded |
| T11 | 器件不符烧录（250E→100E 板） | djtgcfg 拦截（failed to set programming file） |

测试驱动修复：① 时序报告 `NOT MET` 格式解析（原正则只匹配 `met`，违例时裕量误显 0）；② 错误解释补充 Yosys "not part of the design" 措辞；③ 新增构建前引脚约束检查警告（工具链对缺 LOC 不报错，属初学者陷阱）。

## 风险跟踪

| 风险 | 对策 | 状态 |
| --- | --- | --- |
| Digilent USB 烧录兼容性 | 实板确诊板载 USB 非 FTDI，openFPGALoader 不适用；已回退 Digilent Adept（djtgcfg）并实板烧录成功 | ✅ 已解决 |
| 开源时序模型覆盖为 ISE 子集 | 特性白名单，未验证特性拒绝生成 | M2 |
| 缺 LOC 时工具链静默随机分配引脚 | 词法级端口解析（ANSI/非 ANSI/参数位宽）构建前警告 + 综合网表权威核对；覆盖全部 UCF 与 `<i>`/`[*]` 记法 | ✅ v0.6.0 |
| 错误解释依赖工具链措辞、未知错误无兜底 | paths.json 结构化时序核对 + 通用兜底解释块 | ✅ v0.6.0 |
| 多实例抢占板卡 | GUI 单实例锁 + GUI/MCP 共用跨进程板卡锁 | ✅ v0.6.0 |
| 烧录无校验 | 烧录前器件匹配预检 + 烧录后 IDCODE 回读（djtgcfg 无位流读回，器件级校验） | ✅ v0.6.0 |
| 学期工期有限 | 严守业务范围，先闭环后优化 | 持续 |

## M7 — 引脚约束可视化（v0.7.0 已打包，待发布）

目标：让 UCF 约束"看得见、核得对"——映射到 BASYS2 板载资源布局图，并核对冲突 / 未知引脚 / 方向不符 / 缺约束。

开源经验调研（先调研后实现）：

- **Logisim-evolution FPGA Commander**：设计端口与板卡资源双向联动、点击兼容目标高亮 → 本实现板图点击 ↔ 核对表行双向联动、双击跳转 UCF 源码行；
- **OpenFPGA Deck**（VS Code 扩展）：重复引脚 / 未知引脚 / 方向不符三项核对、按外设分组 → 三项核对规则与分组直接借鉴；
- **FPGA Pin Planner / pinout(Rust) / kicad-pinout-generator**：数据与渲染分离、表格化元数据 → 独立 `BoardPins` 数据层 + `PinConstraintWidget` 渲染层；
- **Silinx** 板卡仿真器：板形化界面思路（仅借鉴 UX，不复制 AGPL 代码）。

实现清单：

- [x] `BoardPins` 数据层：62 个用户引脚，源自 Digilent Basys2 RM §8 完整引脚表 + §7 Pmod 电路图交叉核实（含易错引脚 BTN2=M4、AN2=M13、JA3=J3、JB4=B7）；UCF 逐行解析（# 与 // 注释、跨行语句、`<i>` 记法）并记录语句起始行号；
- [x] `PinConstraintWidget`：QPainter 板面布局图（按实物方位：Pmod 顶边、USB/PS2 左、VGA 右、数码管右中、LED/拨码/按键底边），状态着色 灰=空闲 / 绿=已约束 / 红=冲突或未知 / 黄=方向不符；悬停提示占用网络；核对表（信号/引脚/板载资源/状态/文件:行号）+ 缺 LOC 端口列表 + 统计摘要 + 图例 + 刷新按钮；
- [x] MainWindow 集成：**工具菜单 → 引脚约束可视化** 非模态工具窗（取代输出面板页签）；工程打开 / UCF 保存 / 构建完成自动刷新（窗口打开时）；深色主题适配；
- [x] 可视化分配生成 UCF：端口树（含逐位展开）选中 + 板图点击分配（蓝框=兼容且空闲/同网络目标）；总线整组映射（LED/SW/BTN/7SEG 段码与位码）；占用冲突与方向不符拦截；清除所选 / 重置为文件；「生成 UCF」保留非 LOC 语句写回，新建 generated.ucf 自动加入工程并保存，编辑器无未保存修改时自动重载；
- [x] 自检新增 5 例（板卡引脚表 / UCF 行号与跨行 / 冲突-未知-方向核对 / UCF 生成保留与回读 / 整组映射与方向兼容），`--selftest` 22/22 通过；
- [x] 实现期修复：`pinUsers` 原始 `<i>` 记法与归一化 `[i]` 比较不一致导致同总线重分配误判占用；板侧 `in/out` 与端口 `input/output` 未归一导致方向兼容恒假；
- [x] 修复 `scripts/build.ps1` 潜藏 bug：`-DCMAKE_BUILD_TYPE=$BuildType` 未加引号，PowerShell 参数模式下以 `-` 开头的裸参数不做变量展开，字面量 `$BuildType` 写入 CMake 缓存导致 ninja 解析失败；加引号修复；
- [x] GUI 截图验证四组：`docs/screenshot-m7-pins.png`（工具窗亮色正常）、`screenshot-m7-pins-assign.png`（整组分配待生成）、`screenshot-m7-pins-issues.png`（亮色含冲突/方向不符/缺约束）、`screenshot-m7-pins-dark.png`（深色）。验证时桌面有旧版实例占用单实例锁，改用同源码编译的验证程序（独立 QSettings 组织名、不触碰运行中实例）渲染截取，并以合成鼠标事件验证点击分配闭环。

后续候选：点击空闲板载资源回写 LOC（Logisim 式点击映射）、核对结果经 MCP 工具暴露给 AI Agent。
## v0.7.0 — 内置工具链打包（安装即用）

目标：消除"装完软件还要手动装 Node/silinx/仿真器"的分发缺口，Windows 主包开箱即用。

- [x] `BundledTools` 解析层：用户已配置有效路径 > 包内 tools/ 捆绑 > PATH/常见安装位置；`ToolchainConfig::load()` 与「自动检测 PATH」统一走此优先级，不写回设置；
- [x] `package-win.ps1` 内置：tools/node（Node.js + silinx-fpga 含嵌套依赖与 npm 风格 shim）、tools/iverilog（bin+lib+MinGW 运行库）、tools/ghdl（bin+lib+include）、tools/adept（官方 Runtime/Utilities 安装器 + 安装说明）、mcp（含 node_modules 与测试脚本）+ skills、THIRD-PARTY-NOTICES.md；
- [x] MCP `server.mjs` 同步捆绑解析（mcp/../tools），包内 node 即可驱动；修复缺失的 `fileURLToPath` 导入；
- [x] 烧录器缺失引导：FlashManager / ErrorExplainer 指向包内 tools/adept 安装器（USB 驱动无法便携化，唯一需安装组件）；
- [x] 自检新增 4 例捆绑解析用例，`--selftest` 26/26；
- [x] **干净环境验收**（临时清空工具链注册表 + PATH 仅 system32）：包内自检 26/26；零配置 CLI 构建走包内 shim 生成 72,738 B 比特流；包内 iverilog/GHDL 仿真均生成 VCD；包内 node 驱动 MCP 闭环含实板烧录（Programming succeeded + IDCODE 100 次）；验收后注册表已恢复；
- [x] 仓库回归：test-suite 11/11（含实板）；
- 产物：便携版 zip 约 209 MB（解压 425.6 MB）、Inno Setup 安装包；版本 0.7.0（M7 + 内置工具链，待发布）。

## v0.8.0-beta — 安装向导集成 Adept + 烧录器路径使用时重解析

背景：v0.7.0-alpha 用户反馈——djtgcfg 已装在默认路径，但 ISE-LTS 启动时一次性解析并缓存工具路径，运行期间安装 Adept 后不重启就一直报「烧录器未就绪」；且「未找到 exe」与「找到但进程启动失败」两类错误混在一起。

- [x] `ToolchainConfig::refreshMissing()`：仅对为空/失效的路径重新解析（有效配置不动、不写回设置）；MainWindow 在构建/仿真/烧录/平台 Flash/检测入口统一调用——**运行期间新装工具无需重启即可生效**；
- [x] 错误区分：FlashManager 缺失路径报「未找到 djtgcfg.exe（已搜索 PATH 与默认安装位置）」，FailedToStart 报「找到烧录器但进程启动失败」；预检 runSync 增加 started 出参区分进程未启动与退出码非 0；ErrorExplainer 拆分为「未找到烧录器」与「烧录器进程启动失败」两条规则；
- [x] 安装向导集成 Adept：installer.iss 新增 adept 任务（默认勾选），[Run] 以 NSIS `/S` 静默依次安装包内 Runtime + Utilities（shellexec 尊重 UAC），[Code] 检测默认位置已有 djtgcfg.exe 则自动隐藏/跳过；/SILENT 无人值守时跳过以免阻塞；
- [x] 烧录日志落盘工程 `build/flash.log`（含错误解释），便于无界面排查与反馈附带日志；
- [x] CLI 新增 `--flash`（对已构建工程直接烧录）与 `--detect`（板卡检测），便于脚本化与无头验证；
- [x] 自检新增 3 例（失效路径重解析 / 刷新不改动有效配置 / 烧录错误两类区分），`--selftest` 29/29；
- 实板复测（先开 ISE-LTS 再装 Adept、不重启重试）由团队成员在另一台电脑执行；
- 产物：便携版 zip + Inno Setup 安装包，GitHub prerelease `v0.8.0-beta`。
