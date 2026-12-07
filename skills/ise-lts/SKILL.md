---
name: ise-lts
description: 通过 ISE(LTS) MCP 服务为 BASYS2（Spartan-3E）开发板构建 Verilog 工程、生成比特流、烧录板卡（含平台 Flash 持久化）、仿真 Verilog/VHDL 并查询报告。当用户要求综合/构建/烧录/仿真 BASYS2、XC3S100E/XC3S250E 设计，或查询 FPGA 资源占用与时序报告时使用。
---

# ISE(LTS) FPGA 构建与烧录

通过 `ise-lts` MCP 服务驱动开源工具链（silinx-fpga + Digilent Adept djtgcfg），无需 Xilinx ISE。

## 前置条件

1. Node.js ≥ 18；`npm install -g silinx-fpga`
2. Digilent Adept Runtime + Utilities（含 `djtgcfg`，Windows 默认位于 `C:\Program Files (x86)\Digilent\AdeptUtilities\`）。BASYS2 板载 USB 为 Atmel AT90USB2 + Adept 固件（非 FTDI），openFPGALoader 不适用
3. MCP 服务已配置（见下）

## MCP 配置

```json
{
  "mcpServers": {
    "ise-lts": {
      "command": "node",
      "args": ["<仓库路径>/mcp/server.mjs"],
      "env": {
        "ISELTS_SILINX": "silinx-fpga",
        "ISELTS_LOADER": "djtgcfg",
        "ISELTS_SIMULATOR": "<iverilog.exe 路径，可选>",
        "ISELTS_GHDL": "<ghdl.exe 路径，可选>"
      }
    }
  }
}
```

`ISELTS_SILINX` / `ISELTS_LOADER` 可填可执行文件完整路径（Windows 的 `.cmd` shim 会自动解析为 node + JS 直启）。

## 工具

| 工具 | 参数 | 用途 |
| --- | --- | --- |
| `build_project` | `project`（.ilsproj 路径），可选 `effort`/`seed`/`force` | 一体化构建：综合→布局布线→时序→比特流；返回比特流路径/大小/时序摘要。输入未变时命中增量缓存（`cached=true`），`force=true` 强制重建 |
| `get_build_status` | `project` | 比特流是否存在、大小、修改时间、时序摘要 |
| `get_report` | `project` | 资源占用（`<top>_stat.txt`）与时序（`timing.txt`）全文 |
| `detect_board` | 无 | Digilent USB 板卡检测 |
| `flash_bitstream` | `project` 或 `bitstream`，可选 `device`/`index` | 烧录到 BASYS2：`index=0`（默认）烧 FPGA（易失）；`index=1` 烧平台 Flash XCF02S（断电保持，自动 bit→MCS）。烧录前器件匹配预检（不符拦截），烧录后 IDCODE 回读校验（器件级） |
| `simulate_project` | `project`，可选 `simTimeNs`（默认 2000000） | 仿真：Verilog 自动生成 testbench 走 Icarus Verilog；含 .vhd 源文件时走 GHDL；返回 VCD 波形路径 |

## 标准工作流

1. `build_project` 构建工程；失败时读 `logTail` 定位错误（含 `文件:行号`）。返回 `cached=true` 表示输入未变化、复用了上次产物；改了代码却仍命中缓存时用 `force=true`
2. 检查返回的 `timing`：约束未满足（slack 为负）时告知用户，可建议降频或优化逻辑
3. `detect_board` 确认板卡连接；未检测到则提示检查 USB 线与 Adept 驱动
4. `flash_bitstream` 烧录；返回的 `preflight`/`verify` 字段给出器件预检与 IDCODE 校验结果。`stage=preflight` 失败说明比特流器件与实板不符（未执行烧录），按实板器件重建；`stage=lock` 失败说明板卡被其他实例占用，稍后重试。成功后提示用户观察板卡行为。需断电保持时用 `index=1` 烧平台 Flash，并提示按 PROG 键或重新上电加载
5. 需要细节时用 `get_report` / `get_build_status`
6. 上板前验证逻辑用 `simulate_project` 生成 VCD 波形（桌面端「仿真波形」页可查看）

## 工程格式

`.ilsproj` 为 JSON：`name`、`device`（`xc3s100e-cp132-4` / `xc3s250e-cp132-4`）、`topModule`、`sources`（.v/.vhd 相对路径）、`constraints`（.ucf，仿真时可空）。新建工程可参照 `examples/blinky`（Verilog）或 `examples/vhdl_counter`（VHDL 仿真，顶层为 testbench 实体）。

**器件必须与实板一致**：Basys2-100 用 `xc3s100e-cp132-4`，Basys2-250 用 `xc3s250e-cp132-4`；可用 `djtgcfg init -d Basys2` 读 JTAG IDCODE 确认。

## 注意

- 综合仅支持 Verilog（WASM 工具链限制）；VHDL 仅支持仿真（GHDL），不支持 VHDL 综合
- UCF 必须提供引脚 LOC，时钟建议加 PERIOD 约束；多 UCF 文件构建时自动合并
- 仿真器（iverilog/GHDL）为可选组件，未配置时仅仿真不可用，构建/烧录不受影响
- 烧录失败常见原因：板卡未连接、Adept 运行时未装、USB 线仅供电、器件型号与比特流不符（预检拦截）、板卡被其他 ISE-LTS/MCP 实例占用（板卡锁）
- GUI 与 MCP 共用板卡互斥锁（`%TEMP%/iselts-board.lock`）与增量缓存（`build/.iselts-build.json`）；GUI 为单实例
- 构建产物在工程目录 `build/` 下：`.bit`、`.mcs`（Flash）、`timing.txt`、`<top>_stat.txt`、`routed.xdl`、`sim.vcd`（仿真）