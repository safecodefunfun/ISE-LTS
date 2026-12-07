import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";
import path from "node:path";
import fs from "node:fs";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const blinky = path.resolve(here, "../examples/blinky/blinky.ilsproj");
const vhdl = path.resolve(here, "../examples/vhdl_counter/vhdl_counter.ilsproj");

const transport = new StdioClientTransport({ command: process.execPath, args: [path.join(here, "server.mjs")] });
const client = new Client({ name: "ise-lts-m5-test", version: "0.0.1" });
await client.connect(transport);

let pass = 0, fail = 0;
const check = (name, ok, extra = "") => {
  console.log(`${ok ? "PASS" : "FAIL"}  ${name}${extra ? "  " + extra : ""}`);
  ok ? pass++ : fail++;
};

const { tools } = await client.listTools();
check("simulate_project 工具已注册", tools.some((t) => t.name === "simulate_project"));

console.log("\n--- Verilog 仿真 ---");
const sv = await client.callTool({ name: "simulate_project", arguments: { project: blinky, simTimeNs: 100000 } });
const svr = JSON.parse(sv.content[0].text);
check("Verilog 仿真生成 VCD", svr.ok && fs.existsSync(svr.vcd), svr.vcd || svr.log?.split("\n").slice(-2).join(" "));

console.log("\n--- VHDL 仿真 ---");
const sh = await client.callTool({ name: "simulate_project", arguments: { project: vhdl, simTimeNs: 200000 } });
const shr = JSON.parse(sh.content[0].text);
check("VHDL 仿真生成 VCD", shr.ok && fs.existsSync(shr.vcd), shr.language || shr.log?.split("\n").slice(-2).join(" "));

console.log("\n--- 平台 Flash 烧录（index=1，MCS 自动转换）---");
const detect = await client.callTool({ name: "detect_board", arguments: {} });
const dr = JSON.parse(detect.content[0].text);
if (dr.ok) {
  const fl = await client.callTool({ name: "flash_bitstream", arguments: { project: blinky, index: 1 } });
  const fr = JSON.parse(fl.content[0].text);
  check("Flash 烧录 succeeded", fr.ok && fr.target === "platform-flash", fr.file);
  check("MCS 文件已生成", fs.existsSync(fr.file));
} else {
  console.log("SKIP  Flash 烧录（未检测到板卡）");
}

console.log(`\n=== M5 冒烟测试：${pass} 通过 / ${fail} 失败 ===`);
await client.close();
process.exit(fail ? 1 : 0);