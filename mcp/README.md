# ISE(LTS) MCP 服务

stdio MCP 服务器，供 AI Agent 调用 BASYS2 构建 / 烧录 / 查询能力。

## 运行

```bash
npm install
node server.mjs        # stdio 传输，由 MCP 客户端拉起
npm test               # 闭环测试：build → status → report → detect → flash（板卡接入时）
```

## 环境变量

| 变量 | 默认 | 说明 |
| --- | --- | --- |
| `ISELTS_SILINX` | `silinx-fpga` | silinx-fpga CLI（名称或完整路径，.cmd shim 自动解析） |
| `ISELTS_LOADER` | `djtgcfg` | Digilent Adept 命令行工具（名称或完整路径；Windows 额外回退 `Program Files (x86)\Digilent\AdeptUtilities\djtgcfg.exe`）。BASYS2 板载 USB 非 FTDI，openFPGALoader 不适用 |

## 工具列表

- `build_project(project, effort?, seed?)` — 一体化构建，返回比特流与时序摘要
- `get_build_status(project)` — 构建产物状态
- `get_report(project)` — 资源 / 时序报告全文
- `detect_board()` — Digilent 板卡检测（djtgcfg enum）
- `flash_bitstream(project | bitstream, device?, index?)` — 烧录（djtgcfg prog，默认设备 Basys2、器件 0 = FPGA）

配套 AI Skill 见 `../skills/ise-lts/SKILL.md`。