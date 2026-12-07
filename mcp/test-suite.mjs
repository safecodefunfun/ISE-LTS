#!/usr/bin/env node
// ISE(LTS) 多场景测试套件：经 MCP 驱动构建/检测/烧录，逐例断言。
// 用法: node test-suite.mjs [--no-flash]
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const noFlash = process.argv.includes("--no-flash");
const root = fs.mkdtempSync(path.join(os.tmpdir(), "iselts-suite-"));

function mkproj(name, device, verilog, ucf) {
  const dir = path.join(root, name);
  fs.mkdirSync(dir, { recursive: true });
  fs.writeFileSync(path.join(dir, "top.v"), verilog);
  fs.writeFileSync(path.join(dir, "basys2.ucf"), ucf);
  const proj = path.join(dir, `${name}.ilsproj`);
  fs.writeFileSync(proj, JSON.stringify({
    name, device, topModule: "top", formatVersion: 1,
    sources: ["top.v"], constraints: ["basys2.ucf"],
  }, null, 2));
  return proj;
}

const BLINKY_V = `module top(input wire clk, input wire btn, output reg led);
  reg [23:0] counter = 0;
  always @(posedge clk) begin
    counter <= counter + 1;
    if (btn) led <= counter[23]; else led <= 1'b0;
  end
endmodule
`;
const BLINKY_UCF = `NET "clk" LOC = "B8";
NET "btn" LOC = "G12";
NET "led" LOC = "M5";
NET "clk" PERIOD = 20 ns;
`;
const ADDER_V = `module top(input wire [3:0] a, input wire [3:0] b, output wire [4:0] sum);
  assign sum = a + b;
endmodule
`;
const ADDER_UCF = `NET "a[0]" LOC = "P11";
NET "a[1]" LOC = "L3";
NET "a[2]" LOC = "K3";
NET "a[3]" LOC = "B4";
NET "b[0]" LOC = "G3";
NET "b[1]" LOC = "F3";
NET "b[2]" LOC = "E2";
NET "b[3]" LOC = "N3";
NET "sum[0]" LOC = "M5";
NET "sum[1]" LOC = "M11";
NET "sum[2]" LOC = "P7";
NET "sum[3]" LOC = "P6";
NET "sum[4]" LOC = "N5";
`;
const PWM_V = `module top(input wire clk, output reg led);
  reg [7:0] cnt = 0;
  reg [7:0] duty = 0;
  reg [15:0] slow = 0;
  always @(posedge clk) begin
    cnt <= cnt + 1;
    slow <= slow + 1;
    if (slow == 0) duty <= duty + 1;
    led <= (cnt < duty);
  end
endmodule
`;
const PWM_UCF = `NET "clk" LOC = "B8";
NET "led" LOC = "M5";
NET "clk" PERIOD = 20 ns;
`;

const transport = new StdioClientTransport({
  command: process.execPath,
  args: [path.join(here, "server.mjs")],
});
const client = new Client({ name: "ise-lts-suite", version: "0.0.1" });
await client.connect(transport);

async function call(name, args) {
  const r = await client.callTool({ name, arguments: args });
  try { return JSON.parse(r.content[0].text); }
  catch { return { ok: !r.isError, raw: r.content[0].text }; }
}

const results = [];
function record(id, title, pass, detail) {
  results.push({ id, title, pass, detail });
  console.log(`${pass ? "PASS" : "FAIL"}  ${id}  ${title}${detail ? "  — " + detail : ""}`);
}

// T1 基线时序设计
{
  const p = mkproj("t1_blinky", "xc3s100e-cp132-4", BLINKY_V, BLINKY_UCF);
  const r = await call("build_project", { project: p });
  record("T1", "基线时序设计构建", r.ok && r.bitstreamBytes > 0 && /met/.test(r.timing || ""),
    `${r.bitstreamBytes} B, ${r.durationSec}s`);
}
// T2 纯组合逻辑（无时钟约束）
{
  const p = mkproj("t2_adder", "xc3s100e-cp132-4", ADDER_V, ADDER_UCF);
  const r = await call("build_project", { project: p });
  record("T2", "组合逻辑 4 位加法器", r.ok && r.bitstreamBytes > 0, `${r.bitstreamBytes} B`);
}
// T3 PWM 呼吸灯
{
  const p = mkproj("t3_pwm", "xc3s100e-cp132-4", PWM_V, PWM_UCF);
  const r = await call("build_project", { project: p });
  record("T3", "PWM 呼吸灯构建", r.ok && /met/.test(r.timing || ""), `${r.bitstreamBytes} B`);
  globalThis.__pwm = p;
}
// T4 时序违例（PERIOD 2ns 远超器件能力）
{
  const p = mkproj("t4_fast", "xc3s100e-cp132-4", BLINKY_V,
    BLINKY_UCF.replace("PERIOD = 20 ns", "PERIOD = 2 ns"));
  const r = await call("build_project", { project: p });
  const violated = !r.ok || /not met|slack.*-/.test((r.timing || "") + (r.logTail || ""));
  record("T4", "时序违例被检出", violated, r.ok ? "构建完成但时序报告标记违例" : "构建失败并报告违例");
}
// T5 语法错误
{
  const p = mkproj("t5_syntax", "xc3s100e-cp132-4",
    BLINKY_V.replace("led <= 1'b0;", "led <= 1'b0"), BLINKY_UCF);
  const r = await call("build_project", { project: p });
  record("T5", "语法错误被拒绝", !r.ok && /syntax error/i.test(r.logTail || ""), "syntax error");
}
// T6 缺失模块
{
  const p = mkproj("t6_missing", "xc3s100e-cp132-4",
    `module top(input wire clk, output wire led);
  ghost u0(.clk(clk), .q(led));
endmodule
`, BLINKY_UCF.replace('NET "btn" LOC = "G12";\n', ""));
  const r = await call("build_project", { project: p });
  record("T6", "缺失模块被拒绝", !r.ok, (r.logTail || "").split("\n").slice(-2).join(" "));
}
// T7 引脚约束缺失（特征测试：工具链静默自动分配，应用层另有构建前警告）
{
  const p = mkproj("t7_noloc", "xc3s100e-cp132-4", BLINKY_V,
    BLINKY_UCF.replace('NET "led" LOC = "M5";\n', ""));
  const r = await call("build_project", { project: p });
  record("T7", "缺 LOC 静默自动分配（特征记录）", r.ok && r.bitstreamBytes > 0,
    "工具链不报错；Qt 应用构建前会输出 [警告]");
}
// T8 不支持器件
{
  const p = mkproj("t8_badpart", "xc3s9999-cp132-4", BLINKY_V, BLINKY_UCF);
  const r = await call("build_project", { project: p });
  record("T8", "不支持器件被拒绝", !r.ok, (r.logTail || "").split("\n").slice(-2).join(" "));
}
// T9 板卡检测
let boardOk = false;
{
  const r = await call("detect_board", {});
  boardOk = r.ok;
  record("T9", "板卡检测", r.ok, (r.log || "").match(/Product Name:\s*(.+)/)?.[1] || "未检测到");
}
// T10 实板烧录 PWM
if (!noFlash && boardOk) {
  const r = await call("flash_bitstream", { project: globalThis.__pwm });
  record("T10", "实板烧录 PWM", r.ok, r.ok ? "Programming succeeded" : (r.log || "").split("\n").pop());
}
// T11 器件不符烧录（250E 比特流 → 100E 板）
if (!noFlash && boardOk) {
  const p = mkproj("t11_mismatch", "xc3s250e-cp132-4", BLINKY_V, BLINKY_UCF);
  const b = await call("build_project", { project: p });
  if (b.ok) {
    const r = await call("flash_bitstream", { project: p });
    record("T11", "器件不符烧录被拦截", !r.ok, r.ok ? "警告：烧录器未拦截器件不符" : (r.log || "").split("\n").pop());
  } else {
    record("T11", "器件不符烧录被拦截", false, "250E 构建失败，无法测试");
  }
}

await client.close();
fs.rmSync(root, { recursive: true, force: true });
const failed = results.filter((r) => !r.pass);
console.log(`\n${results.length - failed.length}/${results.length} PASS`);
process.exit(failed.length ? 1 : 0);