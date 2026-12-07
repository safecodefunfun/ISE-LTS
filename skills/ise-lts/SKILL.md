---
name: ise-lts
description: 通过 ISE(LTS) MCP 服务为 BASYS2（Spartan-3E）开发板构建 Verilog 工程、生成比特流、烧录板卡并查询报告。当用户要求综合/构建/烧录 BASYS2、XC3S100E/XC3S250E 设计，或查询 FPGA 资源占用与时序报告时使用。
---

# ISE(LTS) FPGA 构建与烧录

通过 `ise-lts` MCP 服务驱动开源工具链（silinx-fpga + openFPGALoader），无需 Xilinx ISE。

## 前置条件

1. Node.js ≥ 18；`npm install -g silinx-fpga`
2. openFPGALoader（Windows 可用 MSYS2 包 `mingw-w64-ucrt-x86_64-openFPGALoader`，或置于 `%USERPROFILE%\tools\openFPGALoader\ucrt64\bin\`）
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
        "ISELTS_LOADER": "openFPGALoader"
      }
    }
  }
}
```

`ISELTS_SILINX` / `ISELTS_LOADER` 可填可执行文件完整路径（Windows 的 `.cmd` shim 会自动解析为 node + JS 直启）。

## 工具

| 工具 | 参数 | 用途 |
| --- | --- | --- |
| `build_project` | `project`（.ilsproj 路径），可选 `effort`/`seed` | 一体化构建：综合→布局布线→时序→比特流；返回比特流路径/大小/时序摘要 |
| `get_build_status` | `project` | 比特流是否存在、大小、修改时间、时序摘要 |
| `get_report` | `project` | 资源占用（`<top>_stat.txt`）与时序（`timing.txt`）全文 |
| `detect_board` | 无 | Digilent USB 板卡检测 |
| `flash_bitstream` | `project` 或 `bitstream` | 烧录 `.bit` 到 BASYS2 |

## 标准工作流

1. `build_project` 构建工程；失败时读 `logTail` 定位错误（含 `文件:行号`）
2. 检查返回的 `timing`：约束未满足（slack 为负）时告知用户，可建议降频或优化逻辑
3. `detect_board` 确认板卡连接；未检测到则提示检查 USB 线与驱动（UsbDk/WinUSB）
4. `flash_bitstream` 烧录；成功后提示用户观察板卡行为
5. 需要细节时用 `get_report` / `get_build_status`

## 工程格式

`.ilsproj` 为 JSON：`name`、`device`（`xc3s250e-cp132-4` / `xc3s100e-cp132-4`）、`topModule`、`sources`（.v 相对路径）、`constraints`（.ucf）。新建工程可参照 `examples/blinky`。

## 注意

- 首期仅支持 Verilog；UCF 必须提供引脚 LOC，时钟建议加 PERIOD 约束
- 烧录失败常见原因：板卡未连接、驱动未装（UsbDk）、USB 线仅供电
- 构建产物在工程目录 `build/` 下：`.bit`、`timing.txt`、`<top>_stat.txt`、`routed.xdl`