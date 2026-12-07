#!/usr/bin/env node
import { McpServer } from "@modelcontextprotocol/sdk/server/mcp.js";
import { StdioServerTransport } from "@modelcontextprotocol/sdk/server/stdio.js";
import { z } from "zod";
import { spawn } from "node:child_process";
import fs from "node:fs";
import path from "node:path";

const SILINX = process.env.ISELTS_SILINX || "silinx-fpga";
const LOADER = process.env.ISELTS_LOADER || "djtgcfg";

function bitToMcs(bitPath) {
  const data = fs.readFileSync(bitPath);
  let pos = 13, payload = null;
  while (pos < data.length) {
    const key = String.fromCharCode(data[pos++]);
    if (key === "e") {
      const n = data.readUInt32BE(pos); pos += 4;
      payload = data.subarray(pos, pos + n); break;
    }
    const n = data.readUInt16BE(pos); pos += 2 + n;
  }
  if (!payload) throw new Error("比特流格式无法解析");
  const rec = (addr, type, body) => {
    const b = Buffer.from([body.length, addr >> 8, addr & 0xff, type, ...body]);
    const cs = (-b.reduce((a, c) => a + c, 0)) & 0xff;
    return ":" + b.toString("hex").toUpperCase() + cs.toString(16).toUpperCase().padStart(2, "0");
  };
  const lines = [];
  for (let base = 0; base < payload.length; base += 0x10000) {
    lines.push(rec(0, 4, Buffer.from([base >> 16, (base >> 8) & 0xff])));
    const chunk = payload.subarray(base, base + 0x10000);
    for (let off = 0; off < chunk.length; off += 16)
      lines.push(rec(off, 0, chunk.subarray(off, off + 16)));
  }
  lines.push(rec(0, 1, Buffer.alloc(0)));
  const mcsPath = bitPath.replace(/\.bit$/i, ".mcs");
  fs.writeFileSync(mcsPath, lines.join("\n") + "\n");
  return mcsPath;
}

function findExecutable(name) {
  if (fs.existsSync(name)) return name;
  const exts = process.platform === "win32" ? [".cmd", ".exe", ".bat", ""] : [""];
  for (const dir of (process.env.PATH || "").split(path.delimiter)) {
    if (!dir) continue;
    for (const ext of exts) {
      const p = path.join(dir, name + ext);
      try {
        if (fs.statSync(p).isFile()) return p;
      } catch {}
    }
  }
  if (name === "djtgcfg") {
    const pf86 = process.env["ProgramFiles(x86)"] || path.join(process.env.SYSTEMDRIVE || "C:", "Program Files (x86)");
    const adept = path.join(pf86, "Digilent", "AdeptUtilities", "djtgcfg.exe");
    if (fs.existsSync(adept)) return adept;
  }
  if (name === "openFPGALoader" && process.env.USERPROFILE) {
    const bundled = path.join(process.env.USERPROFILE, "tools", "openFPGALoader", "ucrt64", "bin", "openFPGALoader.exe");
    if (fs.existsSync(bundled)) return bundled;
  }
  return name;
}

function resolveCommand(cmd) {
  cmd = findExecutable(cmd);
  if (/\.(cmd|bat)$/i.test(cmd) && fs.existsSync(cmd)) {
    const text = fs.readFileSync(cmd, "utf8");
    const m = text.match(/(node_modules[\\/][^"\r\n]+?\.js)/);
    if (m) {
      const dir = path.dirname(cmd);
      const script = path.join(dir, m[1]);
      const localNode = path.join(dir, "node.exe");
      const node = fs.existsSync(localNode) ? localNode : "node";
      if (fs.existsSync(script)) return { file: node, prefix: [script] };
    }
  }
  return { file: cmd, prefix: [] };
}

function run(cmd, args, { cwd, timeoutMs = 300000 } = {}) {
  return new Promise((resolve) => {
    const { file, prefix } = resolveCommand(cmd);
    const child = spawn(file, [...prefix, ...args], { cwd, windowsHide: true });
    let out = "";
    const timer = setTimeout(() => child.kill(), timeoutMs);
    child.stdout.on("data", (d) => (out += d));
    child.stderr.on("data", (d) => (out += d));
    child.on("error", (e) => {
      clearTimeout(timer);
      resolve({ code: -1, output: out + `\nspawn error: ${e.message}` });
    });
    child.on("close", (code) => {
      clearTimeout(timer);
      resolve({ code: code ?? -1, output: out });
    });
  });
}

function loadProject(projectPath) {
  const file = path.resolve(projectPath);
  if (!fs.existsSync(file)) throw new Error(`工程文件不存在: ${file}`);
  const obj = JSON.parse(fs.readFileSync(file, "utf8"));
  const dir = path.dirname(file);
  const sources = (obj.sources || []).map((s) => path.resolve(dir, s));
  const constraints = (obj.constraints || []).map((s) => path.resolve(dir, s));
  for (const s of [...sources, ...constraints])
    if (!fs.existsSync(s)) throw new Error(`工程引用的文件不存在: ${s}`);
  if (!sources.length) throw new Error("工程内没有源文件");
  return {
    name: obj.name,
    dir,
    device: obj.device || "xc3s100e-cp132-4",
    top: obj.topModule || "top",
    sources,
    ucf: constraints[0],
    buildDir: path.join(dir, "build"),
    bit: path.join(dir, "build", `${obj.topModule || "top"}.bit`),
  };
}

function tail(text, n = 40) {
  const lines = text.trim().split(/\r?\n/);
  return lines.slice(-n).join("\n");
}

function timingSummary(buildDir) {
  const f = path.join(buildDir, "timing.txt");
  if (!fs.existsSync(f)) return null;
  const text = fs.readFileSync(f, "utf8");
  const lines = text.split(/\r?\n/).filter((l) =>
    /constraint|minimum period|slack|met/i.test(l));
  return lines.join("\n") || text.slice(0, 800);
}

const server = new McpServer({ name: "ise-lts", version: "0.3.0" });

server.registerTool("build_project", {
  description: "构建 ISE(LTS) 工程（.ilsproj）：silinx-fpga 一体化完成综合→布局布线→时序→比特流，返回比特流路径、大小与时序摘要",
  inputSchema: {
    project: z.string().describe(".ilsproj 工程文件路径"),
    effort: z.enum(["normal", "high"]).optional().describe("优化力度，默认 normal"),
    seed: z.number().int().optional().describe("布局布线起始种子，默认 1"),
  },
}, async ({ project, effort, seed }) => {
  try {
    const p = loadProject(project);
    if (!p.ucf || !fs.existsSync(p.ucf)) throw new Error("工程内没有 UCF 约束文件，无法构建");
    const args = ["build", ...p.sources, "--part", p.device, "--top", p.top,
      "--ucf", p.ucf, "--out-dir", p.buildDir, "-o", p.bit];
    if (effort) args.push("--effort", effort);
    if (seed !== undefined) args.push("--seed", String(seed));
    const t0 = Date.now();
    const { code, output } = await run(SILINX, args, { cwd: p.dir });
    const ok = code === 0 && fs.existsSync(p.bit);
    const result = {
      ok,
      exitCode: code,
      durationSec: +((Date.now() - t0) / 1000).toFixed(1),
      bitstream: ok ? p.bit : null,
      bitstreamBytes: ok ? fs.statSync(p.bit).size : null,
      device: p.device,
      top: p.top,
      timing: timingSummary(p.buildDir),
      logTail: tail(output),
    };
    return { content: [{ type: "text", text: JSON.stringify(result, null, 2) }], isError: !ok };
  } catch (e) {
    return { content: [{ type: "text", text: String(e.message || e) }], isError: true };
  }
});

server.registerTool("flash_bitstream", {
  description: "将比特流烧录到 BASYS2 板卡（Digilent Adept：djtgcfg prog）。可传工程路径自动定位最新比特流，或直接传 .bit 路径",
  inputSchema: {
    project: z.string().optional().describe(".ilsproj 工程文件路径"),
    bitstream: z.string().optional().describe(".bit 比特流文件路径（优先于 project）"),
    device: z.string().optional().describe("Adept 设备名，默认 Basys2"),
    index: z.number().int().optional().describe("JTAG 链器件序号，默认 0（FPGA；1 为平台 Flash）"),
  },
}, async ({ project, bitstream, device, index }) => {
  try {
    let bit = bitstream;
    if (!bit) {
      if (!project) throw new Error("需要 project 或 bitstream 参数");
      bit = loadProject(project).bit;
    }
    bit = path.resolve(bit);
    if (!fs.existsSync(bit)) throw new Error(`比特流不存在: ${bit}，请先构建`);
    const idx = index ?? 0;
    let file = bit;
    if (idx === 1) file = bitToMcs(bit);
    const args = ["prog", "-d", device || "Basys2", "-i", String(idx), "-f", file];
    const { code, output } = await run(LOADER, args, { timeoutMs: 300000 });
    const ok = code === 0 && /succeeded/i.test(output);
    return {
      content: [{ type: "text", text: JSON.stringify({ ok, exitCode: code, target: idx === 1 ? "platform-flash" : "fpga", file, log: tail(output) }, null, 2) }],
      isError: !ok,
    };
  } catch (e) {
    return { content: [{ type: "text", text: String(e.message || e) }], isError: true };
  }
});

server.registerTool("detect_board", {
  description: "检测 Digilent USB 连接的 FPGA 板卡（djtgcfg enum）",
  inputSchema: {},
}, async () => {
  const { code, output } = await run(LOADER, ["enum"], { timeoutMs: 60000 });
  const ok = code === 0 && /Found [1-9]/.test(output);
  return {
    content: [{ type: "text", text: JSON.stringify({ ok, exitCode: code, log: tail(output) }, null, 2) }],
    isError: !ok,
  };
});

function findSimulator() {
  if (process.env.ISELTS_SIMULATOR && fs.existsSync(process.env.ISELTS_SIMULATOR))
    return process.env.ISELTS_SIMULATOR;
  const found = findExecutable("iverilog");
  if (found !== "iverilog" && fs.existsSync(found)) return found;
  if (process.env.USERPROFILE) {
    const bundled = path.join(process.env.USERPROFILE, "tools", "iverilog", "pkg", "mingw64", "bin", "iverilog.exe");
    if (fs.existsSync(bundled)) return bundled;
  }
  return null;
}

function findGhdl() {
  if (process.env.ISELTS_GHDL && fs.existsSync(process.env.ISELTS_GHDL)) return process.env.ISELTS_GHDL;
  const found = findExecutable("ghdl");
  if (found !== "ghdl" && fs.existsSync(found)) return found;
  if (process.env.USERPROFILE) {
    const bundled = path.join(process.env.USERPROFILE, "tools", "ghdl", "bin", "ghdl.exe");
    if (fs.existsSync(bundled)) return bundled;
  }
  return null;
}

function genTestbench(p, vcdPath, simTimeNs) {
  let source = "";
  for (const s of p.sources) source += fs.readFileSync(s, "utf8") + "\n";
  const moduleRe = new RegExp("module\\s+" + p.top + "\\s*\\(([^;]*?)\\)\\s*;", "s");
  const m = source.match(moduleRe);
  const ports = [];
  if (m) {
    for (const chunk of m[1].split(",")) {
      const c = chunk.trim();
      const nm = c.match(/(\w+)\s*$/);
      if (!nm) continue;
      const name = nm[1];
      const dir = c.includes("output") ? "output" : c.includes("inout") ? "inout" : "input";
      let range = c.match(/\[(\d+):(\d+)\]/);
      if (!range) range = source.match(new RegExp("(?:input|output|inout)[^;]*?\\[(\\d+):(\\d+)\\][^;]*?\\b" + name + "\\b"));
      ports.push({ name, dir, hi: range ? +range[1] : -1, lo: range ? +range[2] : 0 });
    }
  }
  let tb = "`timescale 1ns/1ps\nmodule tb;\n";
  let clk = "";
  for (const pt of ports) {
    const range = pt.hi >= 0 ? `[${pt.hi}:${pt.lo}] ` : "";
    if (pt.dir === "input") {
      tb += `  reg ${range}${pt.name} = 0;\n`;
      if (/clk|clock/i.test(pt.name)) clk = pt.name;
    } else tb += `  wire ${range}${pt.name};\n`;
  }
  tb += `  ${p.top} uut(` + ports.map((pt) => `.${pt.name}(${pt.name})`).join(", ") + ");\n";
  if (clk) tb += `  always #10 ${clk} = ~${clk};\n`;
  tb += `  initial begin\n    $dumpfile("${vcdPath.replace(/\\/g, "/")}");\n    $dumpvars(0, tb);\n    #${simTimeNs};\n    $display("SIM_DONE");\n    $finish;\n  end\nendmodule\n`;
  return tb;
}

server.registerTool("simulate_project", {
  description: "用 Icarus Verilog 仿真工程：自动生成 testbench（时钟+dumpvars），编译并运行 vvp，生成 VCD 波形。需配置 iverilog（ISELTS_SIMULATOR 或 PATH）",
  inputSchema: {
    project: z.string().describe(".ilsproj 工程文件路径"),
    simTimeNs: z.number().int().optional().describe("仿真时长（ns），默认 2000000"),
  },
}, async ({ project, simTimeNs }) => {
  try {
    const p = loadProject(project);
    const vhdl = p.sources.filter((s) => /\.vhdl?$/i.test(s));
    if (vhdl.length) {
      const ghdl = findGhdl();
      if (!ghdl) throw new Error("未找到 GHDL，请设置 ISELTS_GHDL 环境变量或加入 PATH");
      fs.mkdirSync(p.buildDir, { recursive: true });
      const vcdPath = path.join(p.buildDir, "sim.vcd");
      try { fs.unlinkSync(vcdPath); } catch {}
      const ghdlRun = (args) => new Promise((resolve) => {
        const child = spawn(ghdl, args, { cwd: p.buildDir, windowsHide: true });
        let out = ""; const t = setTimeout(() => child.kill(), 180000);
        child.stdout.on("data", (d) => (out += d)); child.stderr.on("data", (d) => (out += d));
        child.on("error", (e) => { clearTimeout(t); resolve({ code: -1, output: out + e.message }); });
        child.on("close", (c) => { clearTimeout(t); resolve({ code: c ?? -1, output: out }); });
      });
      const a = await ghdlRun(["-a", "--std=08", ...vhdl]);
      if (a.code !== 0) return { content: [{ type: "text", text: JSON.stringify({ ok: false, stage: "analyze", log: tail(a.output) }, null, 2) }], isError: true };
      const e = await ghdlRun(["-e", "--std=08", p.top]);
      if (e.code !== 0) return { content: [{ type: "text", text: JSON.stringify({ ok: false, stage: "elaborate", log: tail(e.output) }, null, 2) }], isError: true };
      const r = await ghdlRun(["-r", "--std=08", p.top, `--vcd=${vcdPath}`, `--stop-time=${simTimeNs ?? 2000000}ns`]);
      const ok = r.code === 0 && fs.existsSync(vcdPath);
      return { content: [{ type: "text", text: JSON.stringify({ ok, language: "vhdl", vcd: ok ? vcdPath : null, log: tail(r.output) }, null, 2) }], isError: !ok };
    }
    const sim = findSimulator();
    if (!sim) throw new Error("未找到 iverilog，请设置 ISELTS_SIMULATOR 环境变量或加入 PATH");
    const binDir = path.dirname(sim);
    const ivlDir = path.join(binDir, "..", "lib", "ivl");
    const vvp = path.join(binDir, process.platform === "win32" ? "vvp.exe" : "vvp");
    fs.mkdirSync(p.buildDir, { recursive: true });
    const vcdPath = path.join(p.buildDir, "sim.vcd");
    const tbPath = path.join(p.buildDir, "tb_auto.v");
    const vvpPath = path.join(p.buildDir, "sim.vvp");
    fs.writeFileSync(tbPath, genTestbench(p, vcdPath, simTimeNs ?? 2000000));
    try { fs.unlinkSync(vcdPath); } catch {}
    const mingw = process.env.USERPROFILE ? path.join(process.env.USERPROFILE, "Qt", "Tools", "mingw1310_64", "bin") : "";
    const envPath = binDir + (mingw && fs.existsSync(mingw) ? path.delimiter + mingw : "") + path.delimiter + (process.env.PATH || "");
    const compile = await new Promise((resolve) => {
      const child = spawn(sim, ["-B", ivlDir, "-o", vvpPath, tbPath, ...p.sources], { cwd: binDir, windowsHide: true, env: { ...process.env, PATH: envPath } });
      let out = ""; const t = setTimeout(() => child.kill(), 120000);
      child.stdout.on("data", (d) => (out += d)); child.stderr.on("data", (d) => (out += d));
      child.on("error", (e) => { clearTimeout(t); resolve({ code: -1, output: out + e.message }); });
      child.on("close", (c) => { clearTimeout(t); resolve({ code: c ?? -1, output: out }); });
    });
    if (compile.code !== 0)
      return { content: [{ type: "text", text: JSON.stringify({ ok: false, stage: "compile", log: tail(compile.output) }, null, 2) }], isError: true };
    const simRun = await new Promise((resolve) => {
      const child = spawn(vvp, [vvpPath], { cwd: binDir, windowsHide: true, env: { ...process.env, PATH: envPath } });
      let out = ""; const t = setTimeout(() => child.kill(), 180000);
      child.stdout.on("data", (d) => (out += d)); child.stderr.on("data", (d) => (out += d));
      child.on("error", (e) => { clearTimeout(t); resolve({ code: -1, output: out + e.message }); });
      child.on("close", (c) => { clearTimeout(t); resolve({ code: c ?? -1, output: out }); });
    });
    const ok = simRun.code === 0 && fs.existsSync(vcdPath);
    return {
      content: [{ type: "text", text: JSON.stringify({ ok, stage: "run", vcd: ok ? vcdPath : null, log: tail(simRun.output) }, null, 2) }],
      isError: !ok,
    };
  } catch (e) {
    return { content: [{ type: "text", text: String(e.message || e) }], isError: true };
  }
});

server.registerTool("get_report", {
  description: "读取工程最近一次构建的资源占用报告（<top>_stat.txt）与时序报告（timing.txt）",
  inputSchema: { project: z.string().describe(".ilsproj 工程文件路径") },
}, async ({ project }) => {
  try {
    const p = loadProject(project);
    const statFile = path.join(p.buildDir, `${p.top}_stat.txt`);
    const timingFile = path.join(p.buildDir, "timing.txt");
    const stat = fs.existsSync(statFile) ? fs.readFileSync(statFile, "utf8") : null;
    const timing = fs.existsSync(timingFile) ? fs.readFileSync(timingFile, "utf8") : null;
    if (!stat && !timing)
      return { content: [{ type: "text", text: "没有报告，请先执行 build_project" }], isError: true };
    return { content: [{ type: "text", text: `===== 资源占用 =====\n${stat || "(无)"}\n\n===== 时序 =====\n${timing || "(无)"}` }] };
  } catch (e) {
    return { content: [{ type: "text", text: String(e.message || e) }], isError: true };
  }
});

server.registerTool("get_build_status", {
  description: "查询工程构建状态：比特流是否存在、大小、修改时间与时序摘要",
  inputSchema: { project: z.string().describe(".ilsproj 工程文件路径") },
}, async ({ project }) => {
  try {
    const p = loadProject(project);
    const exists = fs.existsSync(p.bit);
    const st = exists ? fs.statSync(p.bit) : null;
    return {
      content: [{
        type: "text", text: JSON.stringify({
          project: p.name, device: p.device, top: p.top,
          built: exists,
          bitstream: exists ? p.bit : null,
          bitstreamBytes: st?.size ?? null,
          modifiedAt: st ? st.mtime.toISOString() : null,
          timing: timingSummary(p.buildDir),
        }, null, 2),
      }],
    };
  } catch (e) {
    return { content: [{ type: "text", text: String(e.message || e) }], isError: true };
  }
});

const transport = new StdioServerTransport();
await server.connect(transport);