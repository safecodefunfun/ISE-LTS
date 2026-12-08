# ISE(LTS)

BASYS2（Xilinx Spartan-3E：XC3S100E / XC3S250E-CP132）的 **Win11 / Linux 原生开发工具**，基于 Qt 6 构建桌面端，封装开源工具链完成「综合 → 布局布线 → 比特流生成 → 烧录」完整流程，替代已停止维护的 Xilinx ISE 14.7 与官方 15.52 GB 虚拟机方案。**Windows 发行包内置 Node.js + silinx-fpga / Icarus Verilog / GHDL 工具链，构建与仿真开箱即用**；烧录只需安装一次 Digilent Adept（安装程序随包附带）。

## 界面预览

M5 仿真波形：自动生成 testbench，Icarus Verilog / GHDL 仿真后渲染 VCD 波形（滚轮缩放、拖动平移）：

![ISE(LTS) M5：Verilog 仿真波形](docs/screenshot-m5-sim.png)

M4 报告可视化：构建成功后自动生成时序指标卡、器件资源占用条形图与关键路径延迟分布：

![ISE(LTS) M4：报告总览](docs/screenshot-m4-report.png)

![ISE(LTS) M4：关键路径分析](docs/screenshot-m4-path.png)

M7 引脚约束可视化：UCF 约束映射到 BASYS2 板载资源布局图，冲突 / 未知引脚 / 方向不符 / 缺约束一目了然（下图为含故意错误的演示工程）：

![ISE(LTS) M7：引脚约束可视化](docs/screenshot-m7-pins-issues.png)

## 项目背景

BASYS2 被大量高校数字逻辑课程使用，但只被 2013 年停更的 ISE 14.7 支持。本项目依托开源社区已验证的 Spartan-3E 开源实现流程（silinx-fpga，比特流与 ISE bitgen 逐字节一致），提供长期可维护的原生工具。

## 构建流程

```
Verilog 源码 + UCF ──► silinx-fpga build（一条命令完成）
                        ├─ Yosys (WebAssembly) 综合 ──► JSON 网表
                        ├─ nextpnr 打包/布局/布线 ──► routed.xdl + 时序/资源报告
                        └─ 位流写入器 ──► .bit（与 ISE bitgen 逐字节一致的基准）
                                              │
                          BASYS2 板卡 ◄── Digilent Adept（djtgcfg）JTAG 烧录
```

## 阶段规划

| 阶段 | 内容 | 状态 |
| --- | --- | --- |
| M1 | Qt 桌面端骨架：工程管理、Verilog/UCF 编辑器、构建流水线封装、烧录入口、日志/报告面板、错误行跳转、演示模式 | ✅ v0.1.0 |
| M2 | 工具链实测联调：silinx-fpga 一体化流程打通，示例工程生成真实比特流；**实板烧录验证通过**（Basys2-100 / XC3S100E，72,738 字节，Programming succeeded） | ✅ v0.2.0 |
| M3 | MCP 服务与 AI Skill：供 AI Agent 调用构建 / 烧录 / 查询状态；MCP 闭环含实板烧录 | ✅ v0.3.0 |
| M4 | 时序/资源可视化、关键路径分析、初学者错误解释、windeployqt 便携版打包与 GitHub Releases 发布 | ✅ v0.4.0 |
| M5 | 功能补全：平台 Flash 持久化烧录、Verilog/VHDL 仿真 + VCD 波形查看、编辑器补全/模板/结构检查、最近工程/多 UCF/深色主题 | ✅ v0.5.0 |
| M6 | 技术债偿还：词法级端口解析 + 网表核对、错误解释结构化与兜底、单实例/板卡互斥、烧录预检与 IDCODE 校验、增量构建缓存 | ✅ v0.6.0 |
| M7 | 引脚约束可视化：工具菜单非模态工具窗，BASYS2 板载资源布局图 + 约束核对 + 冲突/未知/方向/缺约束核对；端口选中点击板图分配（总线整组映射）并生成 UCF | ✅ v0.7.0-alpha（内置工具链打包） |
| M8 | 安装向导引导安装 Adept；工具路径使用时重解析（运行期间安装无需重启）；烧录错误区分「未找到 djtgcfg」与「进程启动失败」；烧录日志落盘 build/flash.log；CLI 新增 --flash / --detect | ✅ v0.8.0-beta |

详见 [docs/roadmap.md](docs/roadmap.md)。

## 功能特性（M7：引脚约束可视化）

- **工具菜单 → 引脚约束可视化**：非模态工具窗（可与编辑器并行操作）。BASYS2 板载资源布局图（Pmod×4 / PS2 / 时钟 / USB 数据口 / VGA / 数码管 / LED / 拨码 / 按键，62 个用户引脚），按约束状态着色：灰=空闲、绿=已约束、红=冲突/未知引脚、黄=方向不符；
- **可视化分配生成 UCF**：端口树选中端口（总线选父节点）后点击板图蓝框资源即分配引脚；总线支持整组映射（LED / 拨码 / 按键 / 数码管段码与位码）；「生成 UCF 文件」写回目标 UCF（保留 PERIOD / IOSTANDARD 等非 LOC 语句与注释），可选新建 `generated.ucf` 并自动加入工程；编辑器中无未保存修改时自动重载；
- 约束核对表（信号 / 引脚 / 板载资源 / 状态 / UCF 文件:行号，未写回显示「待生成」），**双击行跳转 UCF 源码行**；点击板图资源反向选中对应约束行；悬停板图显示占用网络与状态；
- 三项核对：引脚复用冲突、未知引脚（不在 CP132 用户引脚表）、端口方向与板载器件方向不符（如 output 接按键引脚）；另列缺 LOC 约束的顶层端口（工具链会静默随机分配引脚）；
- 引脚数据来自 Digilent Basys2 Reference Manual §8 引脚表与 §7 Pmod 电路图（独立数据层 `BoardPins`，不复制任何 IDE 代码）；UCF 解析支持注释、跨行语句与 `<i>` 总线记法并记录行号；
- 工程打开 / UCF 保存 / 构建完成后自动刷新，另有手动刷新按钮；跟随深色主题。

![引脚约束可视化（深色主题）](docs/screenshot-m7-pins-dark.png)

选中 led[7:0] 后点击 LED 组整组分配，8 位进入「待生成」，蓝框为可分配目标：

![引脚约束可视化（整组分配待生成）](docs/screenshot-m7-pins-assign.png)

## 功能特性（M6）

- **增量构建**：源文件 / UCF / 器件 / 顶层 / 命令做 SHA-256 指纹缓存，输入未变化时 F5 直接复用上次比特流；「构建 → 强制重新构建」（Ctrl+F5）或 MCP `force=true` 绕过缓存。
- **烧录预检与校验**：烧录前解析 `.bit` 器件字段与 JTAG 链实板器件比对，不符直接拦截（不执行烧录）；烧录后 `djtgcfg loop` IDCODE 回读 100 次校验。djtgcfg 不支持位流读回，校验为器件级。
- **单实例与板卡互斥**：GUI 仅允许单实例；GUI 与 MCP 共用跨进程板卡锁，烧录 / 检测全程持锁，两个进程不会同时抢板卡。
- **健壮的端口解析**：构建前 LOC 检查采用词法级 Verilog 解析（ANSI / 非 ANSI 头、参数化位宽、方向继承），覆盖全部 UCF（含 `<i>` 总线记法与 `[*]` 通配）；构建后再用综合网表做权威核对。
- **错误解释加固**：时序违例直接读 `paths.json` 结构化裕量数值；规则未覆盖的失败也会给出关键错误行与排查建议，不再只留退出码。
- **工具栏图标化**：主工具栏改为纯图标（SVG 矢量，深浅主题均清晰），悬停提示保留名称与快捷键；菜单同步带图标。

## 功能特性（M5）

- **仿真（Verilog）**：集成 Icarus Verilog，按顶层端口自动生成 testbench（时钟激励 + `$dumpvars`），编译运行后在「仿真波形」页渲染 VCD 数字波形，支持滚轮缩放与拖动平移；仿真时长可调。
- **仿真（VHDL）**：集成 GHDL（mcode 便携版），分析 → elaborate → 运行 → VCD 全流程；VHDL 工程需提供 testbench 实体并设为顶层。综合仍限 Verilog（WASM 工具链仅 Verilog 前端）。
- **平台 Flash 持久化烧录**（F8）：bit→MCS 自动转换，`djtgcfg prog -d Basys2 -i 1` 烧写板载 XCF02S 平台 Flash，断电后按 PROG 键或重新上电即从 Flash 自动加载程序。
- **编辑器增强**：Verilog 关键字 + 当前文件信号自动补全（Ctrl+Space 或输入触发）；「代码模板」菜单插入 module/always/counter/状态机/testbench 等 9 种片段；构建前自动做 begin/end、module/endmodule、case/endcase、括号配平结构检查并提示。
- **UI 功能**：最近工程列表（最多 8 条）、多 UCF 约束文件自动合并、深色主题切换（视图菜单，持久化）。
- **报告可视化**：构建成功后报告页自动生成三视图——总览（最大频率 / 最小时钟周期 / 建立与保持裕量指标卡 + 器件资源占用条形图 + 综合单元统计）、关键路径（按裕量升序选择路径，延迟分布色条图 + 逐段延迟明细表，数据来自 `paths.json`）、原始报告文本。
- **错误解释**：构建 / 烧录失败时，日志末尾自动附加面向初学者的中文解释块，覆盖语法错误、模块缺失、位宽不匹配、引脚约束缺失、时序不满足、器件不符、工具链未就绪、板卡未连接等常见场景，并给出修复建议。
- **视图菜单**：工程 / 输出面板可随时开关。

- **工程管理**：新建 / 打开工程（`.ilsproj` JSON 格式），管理 Verilog 源文件与 UCF 引脚约束，设置顶层模块，目标器件默认 BASYS2（xc3s250e-cp132-4 / xc3s100e-cp132-4）。
- **代码编辑**：Verilog / UCF 语法高亮、行号、当前行高亮、多标签编辑。
- **一键构建**（F5）：调用 `silinx-fpga build` 一体化完成综合 → 布局布线 → 时序分析 → 比特流；输入未变化时命中增量缓存直接复用产物（Ctrl+F5 强制重建）；UI 按日志实时推进三阶段进度条，失败即终止；工具路径与命令模板可配置。
- **命令行构建**：`iselts.exe <工程.ilsproj> --build` 打开工程并自动构建，便于脚本与 AI Agent 集成。
- **烧录**（F7）：经 Digilent Adept `djtgcfg prog -d Basys2 -i 0 -f <bit>` 下载 `.bit` 到板卡，板卡检测用 `djtgcfg enum`。BASYS2 板载 USB 为 Atmel AT90USB2 + Adept 固件（非 FTDI），openFPGALoader 的 libftdi 通道不适用，故采用 Adept 官方协议。
- **日志与报告**：构建 / 烧录分离日志页；双击含 `文件:行号` 的错误日志行直接跳转源码；报告页展示 `<top>_stat.txt`（资源占用）与 `timing.txt`（时序）。
- **演示模式**：未安装工具链时校验工程输入并打印将执行的完整命令，便于教学演示与界面验收。
- **Windows npm  shim 兼容**：自动解析 `.cmd` 入口为 node + JS 直启，规避 cmd 引号转义问题。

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

**Windows 发行包（v0.7.0 起）已内置全部可捆绑工具，无需手动配置**：

| 包内位置 | 内容 | 说明 |
| --- | --- | --- |
| `tools/node/` | Node.js + silinx-fpga（含 Yosys/WASM、nextpnr、器件数据库） | 构建开箱即用，应用自动优先使用 |
| `tools/iverilog/` | Icarus Verilog 便携版（含运行库） | Verilog 仿真开箱即用 |
| `tools/ghdl/` | GHDL mcode 便携版 | VHDL 仿真开箱即用 |
| `tools/adept/` | Digilent Adept 官方安装程序 + 安装说明 | **烧录唯一需要安装的组件**：安装包（setup.exe）会在安装向导中默认引导安装（已装自动跳过）；便携版手动先装 runtime（USB 驱动，需管理员）再装 utilities。**装完直接重试即可，无需重启 ISE-LTS，也无需配路径** |
| `mcp/` + `skills/` | MCP 服务（含依赖）与 AI Skill | 用包内 `tools/node/node.exe` 即可驱动 |

工具解析优先级：**用户已配置的有效路径 > 包内捆绑 > PATH / 常见安装位置**。「工具 → 工具链设置」的「自动检测 PATH」同样按此优先级填充。v0.8.0 起，路径为空或失效时会在**每次构建/仿真/烧录/检测前自动重新解析**——运行期间新安装的工具（如 Adept）无需重启即可生效。

Linux 包与自行编译场景仍需按下表安装外部工具：

| 工具 | 用途 | 获取方式 |
| --- | --- | --- |
| silinx-fpga | 综合（Yosys/WASM）+ 布局布线（nextpnr）+ 时序 + 比特流，一体化 | `npm install -g silinx-fpga`（Apache-2.0，需 Node.js） |
| Digilent Adept（djtgcfg） | 烧录 / 板卡检测 / 平台 Flash 烧录 | [Adept 下载页](https://digilent.com/reference/software/adept/start)：安装 Runtime + Utilities（Windows 默认位于 `C:\Program Files (x86)\Digilent\AdeptUtilities\djtgcfg.exe`） |
| Icarus Verilog（iverilog，可选） | Verilog 仿真 | [bleyer.org/icarus](https://bleyer.org/icarus/) 或 MSYS2 `mingw-w64-x86_64-iverilog`；需 `iverilog.exe` 与 `vvp.exe` |
| GHDL（可选） | VHDL 仿真 | [ghdl/ghdl releases](https://github.com/ghdl/ghdl/releases) 的 `ghdl-mcode-*-ucrt64.zip` 便携版 |

> 仿真器为可选组件：未配置时仅影响仿真功能，构建/烧录不受影响。iverilog 与 GHDL 路径在「工具链设置」中指定，也可经 `ISELTS_SIMULATOR` / `ISELTS_GHDL` 环境变量提供给 MCP。

> 烧录器也可换用 openFPGALoader（适用于 FTDI 下载线的板卡）；BASYS2 板载 USB 非 FTDI，实测不适用。

命令模板支持占位符 `{sources} {top} {device} {ucf} {builddir} {bit}`，默认模板已按 silinx-fpga 0.6.0 实际 CLI 固化，可按需调整，无需改代码。

> 未安装工具链时可勾选「演示模式」跑通全流程界面演示；示例工程见 `examples/blinky`。

## AI 集成（MCP + Skill）

`mcp/` 提供 stdio MCP 服务器（Node.js），AI Agent 可直接驱动完整流程：

```json
{
  "mcpServers": {
    "ise-lts": {
      "command": "node",
      "args": ["<仓库路径>/mcp/server.mjs"]
    }
  }
}
```

工具：`build_project`（`force=true` 强制重建，默认命中增量缓存）/ `get_build_status` / `get_report` / `detect_board` / `flash_bitstream`（`index=1` 烧平台 Flash，自动 bit→MCS；含器件预检与 IDCODE 校验）/ `simulate_project`（Verilog 自动 testbench / VHDL 走 GHDL，生成 VCD）。配套 Skill 见 `skills/ise-lts/SKILL.md`，闭环测试：`cd mcp && npm install && npm test`（已验证：MCP 构建 → 检测 Basys2-100 → 实板烧录成功）。

## 实板验证记录

- 板卡：Digilent Basys2-100（XC3S100E-CP132），JTAG 链：器件 0 = XC3S100E（FPGA），器件 1 = XCF02S（平台 Flash）
- 示例工程 blinky 按 `xc3s100e-cp132-4` 构建：72,738 字节，时序全满足（clk 最小周期 4.489 ns / 222.8 MHz）
- GUI 与 MCP 两条路径均烧录成功（`Programming succeeded`）；设计行为：按住 BTN0（G12）时 LD0（M5）以约 3 Hz 闪烁（50 MHz 时钟 24 位分频），松开熄灭
- **平台 Flash 持久化**：bit→MCS 转换后经 `djtgcfg prog -i 1` 烧写 XCF02S 成功（`Erase succeeded` / `Programming succeeded`），断电后按 PROG 键可从 Flash 重新加载

## 下载与打包

- **Windows 安装版**：[GitHub Releases](https://github.com/safecodefunfun/ISE-LTS/releases) 下载 `ISE-LTS-<版本>-win64-setup.exe`（Inno Setup 安装向导，含开始菜单/可选桌面快捷方式与卸载器）。**v0.8.0 起安装向导默认勾选「Install Digilent Adept」，首次安装直接完成烧录驱动安装（已装自动跳过；可能弹出 UAC 确认），装完即可烧录。**
- **Windows 便携版**：同页下载 `ISE-LTS-<版本>-win64.zip`，解压即用（已含 Qt 运行库，无需安装 Qt）。**v0.7.0 起内置 Node.js + silinx-fpga / iverilog / GHDL 与 Adept 安装程序（见「工具链配置」），构建/仿真开箱即用，烧录仅需安装一次 Adept。**
- **Linux AppImage**：同页下载 `ISE-LTS-<版本>-x86_64.AppImage`，`chmod +x` 后双击或命令行直接运行（Qt 运行库与平台插件已捆绑，无需安装 Qt；综合/仿真/烧录仍需按「工具链配置」安装外部工具）。
- **自行打包 Windows**：`powershell -File scripts/package-win.ps1`（windeployqt 收集运行库 + 示例工程 + **内置工具链**，输出 zip；工具源路径可用 `-NodeExe / -SilinxPkg / -IverilogDir / -GhdlDir / -AdeptDir` 指定，`-NoTools` 退回仅应用本体）；`powershell -File scripts/package-win-installer.ps1`（Inno Setup 编译安装包）。
- **自行打包 Linux**：`bash scripts/package-linux-appimage.sh`（linuxdeploy + qt 插件捆绑 Qt，输出 AppImage；需 Qt6 开发包）；或 `bash scripts/package-linux.sh`（ldd 收集运行库 + xcb 平台插件，输出 tar.gz，附 `iselts.sh` 启动器）。
- **Qt 版本下限**：源码兼容 Qt 6.2+（Ubuntu 22.04 自带 Qt 6.2 可构建）；Windows 便携/安装包基于 Qt 6.8。

## 测试

- **MCP 多场景套件**：`cd mcp && node test-suite.mjs`（`--no-flash` 跳过实板），11 例覆盖正常设计 / 组合逻辑 / 时序违例 / 语法错误 / 缺失模块 / 缺引脚约束 / 不支持器件 / 板卡检测 / 实板烧录 / 器件不符拦截，当前 11/11 通过。
- **M5 冒烟套件**：`node test-m5.mjs`，5 例覆盖 Verilog 仿真 / VHDL 仿真 / 平台 Flash 烧录 / MCS 生成 / 工具注册，当前 5/5 通过。
- **M6 技术债套件**：`node test-m6.mjs`（`--no-flash` 跳过实板），12 例覆盖增量缓存 / 非 ANSI 端口解析 / 板卡互斥 / 烧录预检与 IDCODE 校验 / MCS 字节序，当前 12/12 通过。
- **C++ 内置自检**：`iselts.exe --selftest`，26 例覆盖端口解析 / UCF 约束 / 网表核对 / 错误解释 / 增量指纹 / MCS 生成 / 板卡引脚表与引脚冲突核对 / 捆绑工具解析，当前 26/26 通过。
- **MCP 闭环**：`npm test`（构建 → 状态 → 报告 → 检测 → 烧录）。
- 测试记录与截图见 [docs/roadmap.md](docs/roadmap.md)。

## 范围边界

本期支持 Verilog 综合 + BASYS2，Verilog/VHDL 仿真；VHDL 综合（需原生 GHDL 插件，与免安装 WASM 路线冲突）、HLS、其他器件与云端协作不在本期范围（见需求文档业务范围与 roadmap）。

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
4. Digilent Basys2 Reference Manual（板载引脚表与 Pmod 电路图）— https://digilent.com/reference/_media/basys2:basys2_rm.pdf
5. Logisim-evolution FPGA Commander（板卡映射交互参考）— https://github.com/logisim-evolution/logisim-evolution
6. OpenFPGA Deck（引脚核对规则参考：重复引脚 / 未知引脚 / 方向不符）— https://github.com/DeeHDee/openfpga-deck