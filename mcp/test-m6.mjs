#!/usr/bin/env node
// M6 技术债专项冒烟：增量缓存 / 非 ANSI 端口解析 / 板卡互斥 / 烧录预检与 IDCODE 校验 / MCS 字节序
// 用法: node test-m6.mjs [--no-flash]
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const noFlash = process.argv.includes("--no-flash");
const root = fs.mkdtempSync(path.join(os.tmpdir(), "iselts-m6-"));
const blinky = path.resolve(here, "../examples/blinky/blinky.ilsproj");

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
const NONANSI_V = `module top(clk, en, cnt);
  parameter W = 4;
  input clk;
  input en;
  output reg [W-1:0] cnt;
  always @(posedge clk) if (en) cnt <= cnt + 1;
endmodule
`;
const NONANSI_UCF = `NET "clk" LOC = "B8";
NET "en" LOC = "G12";
`;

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

const transport = new StdioClientTransport({ command: process.execPath, args: [path.join(here, "server.mjs")] });
const client = new Client({ name: "ise-lts-m6-test", version: "0.0.1" });
await client.connect(transport);

let pass = 0, fail = 0;
const check = (name, ok, extra = "") => {
  console.log(`${ok ? "PASS" : "FAIL"}  ${name}${extra ? "  — " + extra : ""}`);
  ok ? pass++ : fail++;
};
async function call(name, args) {
  const r = await client.callTool({ name, arguments: args });
  try { return JSON.parse(r.content[0].text); }
  catch { return { ok: !r.isError, raw: r.content[0].text }; }
}

console.log("--- M6-1 增量构建缓存 ---");
{
  const p = mkproj("m6_cache", "xc3s100e-cp132-4", BLINKY_V, BLINKY_UCF);
  const r1 = await call("build_project", { project: p, force: true });
  check("首次构建（force）", r1.ok && r1.cached === false, `${r1.bitstreamBytes} B, ${r1.durationSec}s`);
  const r2 = await call("build_project", { project: p });
  check("二次构建命中缓存", r2.ok && r2.cached === true && r2.durationSec === 0, r2.logTail?.split("\n")[0]);
  const r3 = await call("build_project", { project: p, force: true });
  check("force 绕过缓存", r3.ok && r3.cached === false, `${r3.durationSec}s`);
  fs.writeFileSync(path.join(root, "m6_cache", "top.v"), BLINKY_V.replace("counter + 1", "counter + 2"));
  const r4 = await call("build_project", { project: p });
  check("源码变化使缓存失效", r4.ok && r4.cached === false, `${r4.durationSec}s`);
}

console.log("\n--- M6-2 非 ANSI 头 + 参数位宽（仿真 testbench）---");
{
  const p = mkproj("m6_nonansi", "xc3s100e-cp132-4", NONANSI_V, NONANSI_UCF);
  const r = await call("simulate_project", { project: p, simTimeNs: 100000 });
  check("非 ANSI 工程仿真生成 VCD", r.ok && fs.existsSync(r.vcd), r.vcd || r.log?.split("\n").slice(-2).join(" "));
  const tb = fs.readFileSync(path.join(root, "m6_nonansi", "build", "tb_auto.v"), "utf8");
  check("testbench 位宽正确（wire [3:0] cnt）", /wire \[3:0\] cnt/.test(tb) && /reg en/.test(tb));
}

console.log("\n--- M6-3 板卡互斥锁 ---");
{
  const lockPath = path.join(os.tmpdir(), "iselts-board.lock");
  fs.writeFileSync(lockPath, JSON.stringify({ pid: 999999, owner: "test-holder", time: Date.now() }));
  const r = await call("flash_bitstream", { project: blinky });
  check("锁被占用时烧录拒绝", !r.ok && r.stage === "lock", r.log?.split("\n")[0]);
  const d = await call("detect_board", {});
  check("锁被占用时检测拒绝", !d.ok);
  fs.unlinkSync(lockPath);
}

console.log("\n--- M6-4/5/6 实板：预检 + IDCODE 校验 + 平台 Flash ---");
const detect = await call("detect_board", {});
if (!noFlash && detect.ok) {
  const f = await call("flash_bitstream", { project: blinky });
  check("烧录成功且预检/校验通过", f.ok && /器件匹配/.test(f.preflight || "") && /IDCODE 回读 100 次通过/.test(f.verify || ""),
    f.ok ? f.verify : (f.log || "").split("\n").pop());

  const p250 = mkproj("m6_mismatch", "xc3s250e-cp132-4", BLINKY_V, BLINKY_UCF);
  const b = await call("build_project", { project: p250, force: true });
  if (b.ok) {
    const r = await call("flash_bitstream", { project: p250 });
    check("器件不符被预检拦截（未执行烧录）", !r.ok && r.stage === "preflight" && /器件不符/.test(r.log || ""),
      (r.log || "").split("\n")[0]);
  } else {
    check("器件不符被预检拦截（未执行烧录）", false, "250E 构建失败");
  }

  const pf = await call("flash_bitstream", { project: blinky, index: 1 });
  check("平台 Flash 烧录成功（新 MCS 字节序）", pf.ok && pf.target === "platform-flash", pf.ok ? pf.verify : (pf.log || "").split("\n").pop());
  const mcs = fs.readFileSync(pf.file, "utf8");
  check("MCS 扩展线性地址符合 Intel 标准", mcs.startsWith(":020000040000FA") && mcs.includes(":020000040001F9"));
} else {
  console.log("SKIP  实板用例（--no-flash 或未检测到板卡）");
}

await client.close();
fs.rmSync(root, { recursive: true, force: true });
console.log(`\n=== M6 冒烟测试：${pass} 通过 / ${fail} 失败 ===`);
process.exit(fail ? 1 : 0);