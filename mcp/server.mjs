#!/usr/bin/env node
import { McpServer } from "@modelcontextprotocol/sdk/server/mcp.js";
import { StdioServerTransport } from "@modelcontextprotocol/sdk/server/stdio.js";
import { z } from "zod";
import { spawn } from "node:child_process";
import crypto from "node:crypto";
import fs from "node:fs";
import os from "node:os";
import path from "node:path";
import { fileURLToPath } from "node:url";

// 发行包捆绑工具目录：<mcp 目录>/../tools（仓库源码运行时不存在，自动回退 PATH）
const bundledTools = path.join(path.dirname(fileURLToPath(import.meta.url)), "..", "tools");
const bundledSilinx = path.join(bundledTools, "node", "silinx-fpga.cmd");
const SILINX = process.env.ISELTS_SILINX || (fs.existsSync(bundledSilinx) ? bundledSilinx : "silinx-fpga");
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
    // Intel MCS 类型 04：高 16 位线性地址，大端
    lines.push(rec(0, 4, Buffer.from([(base >>> 24) & 0xff, (base >>> 16) & 0xff])));
    const chunk = payload.subarray(base, base + 0x10000);
    for (let off = 0; off < chunk.length; off += 16)
      lines.push(rec(off, 0, chunk.subarray(off, off + 16)));
  }
  lines.push(rec(0, 1, Buffer.alloc(0)));
  const mcsPath = bitPath.replace(/\.bit$/i, ".mcs");
  fs.writeFileSync(mcsPath, lines.join("\n") + "\n");
  return mcsPath;
}

function bitPartName(bitPath) {
  const data = fs.readFileSync(bitPath);
  let pos = 13;
  while (pos < data.length) {
    const key = String.fromCharCode(data[pos++]);
    if (key === "e") return null;
    const n = data.readUInt16BE(pos); pos += 2;
    if (key === "b") return data.subarray(pos, pos + n).toString("latin1").trim();
    pos += n;
  }
  return null;
}

// ---- 跨进程板卡互斥锁（与 GUI BoardLock 同一锁文件协议）----
const boardLockPath = path.join(os.tmpdir(), "iselts-board.lock");
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

async function acquireBoardLock(waitMs = 20000) {
  const t0 = Date.now();
  for (;;) {
    try {
      const fd = fs.openSync(boardLockPath, "wx");
      fs.writeSync(fd, JSON.stringify({ pid: process.pid, owner: "iselts-mcp", time: Date.now() }));
      fs.closeSync(fd);
      return true;
    } catch (e) {
      if (e.code !== "EEXIST") throw e;
      try {
        const o = JSON.parse(fs.readFileSync(boardLockPath, "utf8"));
        if (Date.now() - (o.time || 0) > 120000) { fs.unlinkSync(boardLockPath); continue; }
      } catch {
        try { fs.unlinkSync(boardLockPath); } catch {}
        continue;
      }
      if (Date.now() - t0 > waitMs) return false;
      await sleep(250);
    }
  }
}

function releaseBoardLock() {
  try {
    const o = JSON.parse(fs.readFileSync(boardLockPath, "utf8"));
    if (o.pid === process.pid) fs.unlinkSync(boardLockPath);
  } catch {}
}

async function preflightDevice(bit, dev) {
  let part = "";
  try { part = (bitPartName(bit) || "").toLowerCase(); } catch {}
  if (!part) return { ok: true, note: "无法解析比特流器件字段，跳过器件匹配预检" };
  const init = await run(LOADER, ["init", "-d", dev], { timeoutMs: 20000 });
  if (init.code !== 0) return { ok: false, note: `JTAG 链初始化失败（板卡未连接或被占用）:\n${tail(init.output, 6)}` };
  const m = init.output.match(/Device\s+0:\s*(\S+)/);
  if (!m) return { ok: true, note: "无法解析 JTAG 链器件列表，跳过器件匹配预检" };
  let chain = m[1].toLowerCase();
  if (chain.startsWith("xc")) chain = chain.slice(2);
  if (!part.startsWith(chain))
    return { ok: false, note: `器件不符：比特流目标 ${part}，板上 FPGA 为 ${m[1]}。请按实板器件重新构建后再烧录（本次未执行烧录）` };
  return { ok: true, note: `器件匹配：比特流 ${part} ↔ 板上 ${m[1]}` };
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
    constraints,
    ucf: constraints[0],
    buildDir: path.join(dir, "build"),
    bit: path.join(dir, "build", `${obj.topModule || "top"}.bit`),
  };
}

// ---- 增量构建缓存（与 GUI BuildCache 同一文件格式）----
function buildFingerprint(p, args) {
  const h = crypto.createHash("sha256");
  h.update(args.join("\u0000"));
  h.update(p.device);
  h.update(p.top);
  for (const f of [...p.sources, ...p.constraints]) {
    h.update(f);
    try { h.update(fs.readFileSync(f)); } catch { h.update("<missing>"); }
  }
  return h.digest("hex");
}

const cacheFile = (p) => path.join(p.buildDir, ".iselts-build.json");

function readCache(p) {
  try { return JSON.parse(fs.readFileSync(cacheFile(p), "utf8")); } catch { return null; }
}

function writeCache(p, fingerprint, args) {
  try {
    fs.mkdirSync(p.buildDir, { recursive: true });
    fs.writeFileSync(cacheFile(p), JSON.stringify({
      fingerprint, command: args.join(" "), bit: p.bit, builtAt: new Date().toISOString(),
    }));
  } catch {}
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

const server = new McpServer({ name: "ise-lts", version: "0.6.0" });

server.registerTool("build_project", {
  description: "构建 ISE(LTS) 工程（.ilsproj）：silinx-fpga 一体化完成综合→布局布线→时序→比特流，返回比特流路径、大小与时序摘要。输入未变化时命中增量缓存直接复用产物（force=true 强制重建）",
  inputSchema: {
    project: z.string().describe(".ilsproj 工程文件路径"),
    effort: z.enum(["normal", "high"]).optional().describe("优化力度，默认 normal"),
    seed: z.number().int().optional().describe("布局布线起始种子，默认 1"),
    force: z.boolean().optional().describe("忽略增量缓存强制重新构建，默认 false"),
  },
}, async ({ project, effort, seed, force }) => {
  try {
    const p = loadProject(project);
    if (!p.ucf || !fs.existsSync(p.ucf)) throw new Error("工程内没有 UCF 约束文件，无法构建");
    const args = ["build", ...p.sources, "--part", p.device, "--top", p.top,
      "--ucf", p.ucf, "--out-dir", p.buildDir, "-o", p.bit];
    if (effort) args.push("--effort", effort);
    if (seed !== undefined) args.push("--seed", String(seed));
    const fingerprint = buildFingerprint(p, args);
    const cache = readCache(p);
    if (!force && cache && cache.fingerprint === fingerprint && fs.existsSync(p.bit)) {
      const result = {
        ok: true,
        cached: true,
        exitCode: 0,
        durationSec: 0,
        bitstream: p.bit,
        bitstreamBytes: fs.statSync(p.bit).size,
        device: p.device,
        top: p.top,
        timing: timingSummary(p.buildDir),
        logTail: "[增量] 源文件 / 约束 / 器件 / 命令均未变化，复用上次构建产物（force=true 强制重建）",
      };
      return { content: [{ type: "text", text: JSON.stringify(result, null, 2) }] };
    }
    const t0 = Date.now();
    const { code, output } = await run(SILINX, args, { cwd: p.dir });
    const ok = code === 0 && fs.existsSync(p.bit);
    if (ok) writeCache(p, fingerprint, args);
    const result = {
      ok,
      cached: false,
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
  description: "将比特流烧录到 BASYS2 板卡（Digilent Adept：djtgcfg prog）。烧录前做器件匹配预检，烧录后做 IDCODE 回读校验（器件级；djtgcfg 不支持位流读回）。可传工程路径自动定位最新比特流，或直接传 .bit 路径",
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
    const dev = device || "Basys2";
    let file = bit;
    if (idx === 1) file = bitToMcs(bit);
    if (!(await acquireBoardLock())) {
      return {
        content: [{ type: "text", text: JSON.stringify({ ok: false, stage: "lock", log: `板卡正被其他 ISE-LTS 实例或 MCP 进程占用（${boardLockPath}），请稍后重试` }, null, 2) }],
        isError: true,
      };
    }
    try {
      const pre = await preflightDevice(bit, dev);
      if (!pre.ok) {
        return {
          content: [{ type: "text", text: JSON.stringify({ ok: false, stage: "preflight", target: idx === 1 ? "platform-flash" : "fpga", file, log: pre.note }, null, 2) }],
          isError: true,
        };
      }
      const args = ["prog", "-d", dev, "-i", String(idx), "-f", file];
      const { code, output } = await run(LOADER, args, { timeoutMs: 300000 });
      let ok = code === 0 && /succeeded/i.test(output);
      let verify = null;
      if (ok) {
        const loop = await run(LOADER, ["loop", "-d", dev, "-i", String(idx), "-c", "100"], { timeoutMs: 30000 });
        const vok = loop.code === 0 && /successfully looped/i.test(loop.output);
        verify = vok
          ? "IDCODE 回读 100 次通过，JTAG 链完好（器件级校验；djtgcfg 不支持位流读回）"
          : `IDCODE 回读失败:\n${tail(loop.output, 6)}`;
        ok = vok;
      }
      return {
        content: [{ type: "text", text: JSON.stringify({ ok, exitCode: code, target: idx === 1 ? "platform-flash" : "fpga", file, preflight: pre.note, verify, log: tail(output) }, null, 2) }],
        isError: !ok,
      };
    } finally {
      releaseBoardLock();
    }
  } catch (e) {
    return { content: [{ type: "text", text: String(e.message || e) }], isError: true };
  }
});

server.registerTool("detect_board", {
  description: "检测 Digilent USB 连接的 FPGA 板卡（djtgcfg enum）",
  inputSchema: {},
}, async () => {
  if (!(await acquireBoardLock(5000))) {
    return {
      content: [{ type: "text", text: JSON.stringify({ ok: false, log: "板卡正被其他 ISE-LTS 实例或 MCP 进程占用，请稍后重试" }, null, 2) }],
      isError: true,
    };
  }
  try {
    const { code, output } = await run(LOADER, ["enum"], { timeoutMs: 60000 });
    const ok = code === 0 && /Found [1-9]/.test(output);
    return {
      content: [{ type: "text", text: JSON.stringify({ ok, exitCode: code, log: tail(output) }, null, 2) }],
      isError: !ok,
    };
  } finally {
    releaseBoardLock();
  }
});

function findSimulator() {
  if (process.env.ISELTS_SIMULATOR && fs.existsSync(process.env.ISELTS_SIMULATOR))
    return process.env.ISELTS_SIMULATOR;
  const pkg = path.join(bundledTools, "iverilog", "bin", "iverilog.exe");
  if (fs.existsSync(pkg)) return pkg;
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
  const pkg = path.join(bundledTools, "ghdl", "bin", "ghdl.exe");
  if (fs.existsSync(pkg)) return pkg;
  const found = findExecutable("ghdl");
  if (found !== "ghdl" && fs.existsSync(found)) return found;
  if (process.env.USERPROFILE) {
    const bundled = path.join(process.env.USERPROFILE, "tools", "ghdl", "bin", "ghdl.exe");
    if (fs.existsSync(bundled)) return bundled;
  }
  return null;
}

// ---- Verilog 顶层端口解析（与 C++ VerilogPorts 同逻辑：ANSI/非 ANSI、参数位宽、继承）----
function stripVComments(src) {
  let out = "";
  for (let i = 0; i < src.length;) {
    const c = src[i];
    if (c === "/" && src[i + 1] === "/") { while (i < src.length && src[i] !== "\n") i++; }
    else if (c === "/" && src[i + 1] === "*") { i += 2; while (i + 1 < src.length && !(src[i] === "*" && src[i + 1] === "/")) i++; i = Math.min(i + 2, src.length); out += " "; }
    else if (c === "(" && src[i + 1] === "*") { i += 2; while (i + 1 < src.length && !(src[i] === "*" && src[i + 1] === ")")) i++; i = Math.min(i + 2, src.length); out += " "; }
    else if (c === '"') {
      out += c; i++;
      while (i < src.length) {
        if (src[i] === "\\" && i + 1 < src.length) { out += src[i] + src[i + 1]; i += 2; continue; }
        out += src[i];
        if (src[i] === '"') { i++; break; }
        i++;
      }
    } else { out += c; i++; }
  }
  return out;
}

function matchParen(s, open) {
  let d = 0;
  for (let i = open; i < s.length; i++) {
    if (s[i] === "(") d++;
    else if (s[i] === ")") { if (--d === 0) return i; }
  }
  return -1;
}

function splitTop(s, sep) {
  const out = [];
  let d = 0, start = 0;
  for (let i = 0; i < s.length; i++) {
    const c = s[i];
    if (c === "(" || c === "[" || c === "{") d++;
    else if (c === ")" || c === "]" || c === "}") d--;
    else if (c === sep && d === 0) { out.push(s.slice(start, i)); start = i + 1; }
  }
  out.push(s.slice(start));
  return out;
}

function evalIntExpr(expression, params) {
  const toks = expression.match(/\d+'[sdhbo]?[0-9a-f_]+|\d+|[A-Za-z_][A-Za-z0-9_$]*|[+\-*/%()]/gi) || [];
  for (let i = 0; i < toks.length; i++) {
    if (/^[A-Za-z_]/.test(toks[i]) && !toks[i].includes("'")) {
      if (!(toks[i] in params)) return null;
      toks[i] = String(params[toks[i]]);
    }
  }
  if (!toks.length) return null;
  let pos = 0, ok = true;
  const peek = () => toks[pos] ?? "";
  const take = () => toks[pos++] ?? "";
  function factor() {
    const t = take();
    if (t === "(") { const v = expr(); if (take() !== ")") ok = false; return v; }
    if (t === "-") return -factor();
    if (t === "+") return factor();
    const m = t.match(/^(\d+)'([sdhbo])?([0-9a-f_]+)$/i);
    if (m) {
      const b = { h: 16, b: 2, o: 8 }[(m[2] || "d").toLowerCase()] ?? 10;
      const v = parseInt(m[3].replace(/_/g, ""), b);
      if (Number.isNaN(v)) ok = false;
      return v;
    }
    if (/^\d+$/.test(t)) return parseInt(t, 10);
    ok = false;
    return 0;
  }
  function term() {
    let v = factor();
    for (;;) {
      const t = peek();
      if (t === "*") { take(); v *= factor(); }
      else if (t === "/" || t === "%") { take(); const r = factor(); if (r === 0) { ok = false; return 0; } v = t === "/" ? Math.trunc(v / r) : v % r; }
      else return v;
    }
  }
  function expr() {
    let v = term();
    for (;;) {
      const t = peek();
      if (t === "+") { take(); v += term(); }
      else if (t === "-") { take(); v -= term(); }
      else return v;
    }
  }
  const v = expr();
  return ok && pos === toks.length ? v : null;
}

function collectParams(text, params) {
  const pending = [];
  for (const m of text.matchAll(/\b(?:parameter|localparam)\b([^;]*);/g))
    pending.push(...splitTop(m[1], ","));
  for (let round = 0; round < 2; round++) {
    for (const piece of pending) {
      const m = piece.trim().match(/([A-Za-z_][A-Za-z0-9_$]*)\s*=\s*(.+)$/);
      if (!m) continue;
      const v = evalIntExpr(m[2], params);
      if (v !== null) params[m[1]] = v;
    }
  }
}

function parseVPorts(source, top) {
  const src = stripVComments(source);
  const modRe = new RegExp("\\bmodule\\s+" + top.replace(/[.*+?^${}()|[\]\\]/g, "\\$&") + "\\b");
  const mm = src.match(modRe);
  if (!mm) return [];
  let i = mm.index + mm[0].length;
  const skipWs = () => { while (i < src.length && /\s/.test(src[i])) i++; };
  skipWs();
  const params = {};
  if (src[i] === "#") {
    i++; skipWs();
    if (src[i] === "(") {
      const c = matchParen(src, i);
      if (c < 0) return [];
      collectParams(src.slice(i + 1, c) + ";", params);
      i = c + 1; skipWs();
    }
  }
  if (src[i] !== "(") return [];
  const close = matchParen(src, i);
  if (close < 0) return [];
  const header = src.slice(i + 1, close);
  const semi = src.indexOf(";", close);
  if (semi < 0) return [];
  const endRel = src.slice(semi).search(/\bendmodule\b/);
  const body = src.slice(semi + 1, endRel < 0 ? src.length : semi + endRel);
  collectParams(body, params);
  const applyRange = (text, p) => {
    p.ranged = true;
    const sides = splitTop(text, ":");
    const a = sides.length === 2 ? evalIntExpr(sides[0], params) : null;
    const b = sides.length === 2 ? evalIntExpr(sides[1], params) : null;
    if (a !== null && b !== null) { p.hi = a; p.lo = b; p.widthKnown = true; }
    else p.widthKnown = false;
  };
  const ports = [];
  if (/\b(input|output|inout)\b/.test(header)) {
    let prev = null;
    for (const chunk of splitTop(header, ",")) {
      let c = chunk.trim();
      if (!c) continue;
      c = splitTop(c, "=")[0].trim();
      const dm = c.match(/^(input|output|inout)\b\s*/);
      let p;
      if (dm) {
        p = { name: "", dir: dm[1], hi: -1, lo: 0, ranged: false, widthKnown: true };
        let rest = c.slice(dm[0].length);
        for (;;) {
          const tm = rest.match(/^(?:wire|reg|logic|tri|tri0|tri1|wand|wor|supply0|supply1|signed|unsigned)\b\s*/);
          if (!tm) break;
          rest = rest.slice(tm[0].length);
        }
        const rm = rest.match(/^\[([^\]]*)\]\s*/);
        if (rm) { applyRange(rm[1], p); rest = rest.slice(rm[0].length); }
        const nm = rest.match(/^([A-Za-z_][A-Za-z0-9_$]*)/);
        if (!nm) continue;
        p.name = nm[1];
        prev = p;
      } else {
        const nm = c.match(/^([A-Za-z_][A-Za-z0-9_$]*)$/);
        if (!nm || !prev) continue;
        p = { ...prev, name: nm[1] };
      }
      ports.push(p);
    }
  } else {
    for (const chunk of splitTop(header, ",")) {
      const nm = chunk.trim().match(/^([A-Za-z_][A-Za-z0-9_$]*)$/);
      if (nm) ports.push({ name: nm[1], dir: "input", hi: -1, lo: 0, ranged: false, widthKnown: true });
    }
    for (const dm of body.matchAll(/\b(input|output|inout)\b\s*((?:(?:wire|reg|logic|signed|unsigned)\s+)*)(\[[^\]]*\]\s*)?([^;]+);/g)) {
      for (const piece of dm[4].split(",")) {
        const nm = piece.trim().match(/^([A-Za-z_][A-Za-z0-9_$]*)$/);
        if (!nm) continue;
        const p = ports.find((x) => x.name === nm[1]);
        if (!p) continue;
        p.dir = dm[1];
        if (dm[3] && dm[3].trim()) applyRange(dm[3].trim().slice(1, -1), p);
      }
    }
  }
  return ports;
}

function genTestbench(p, vcdPath, simTimeNs) {
  let source = "";
  for (const s of p.sources) source += fs.readFileSync(s, "utf8") + "\n";
  const ports = parseVPorts(source, p.top).map((pt) => ({
    name: pt.name,
    dir: pt.dir || "input",
    hi: pt.ranged && pt.widthKnown ? pt.hi : -1,
    lo: pt.ranged && pt.widthKnown ? pt.lo : 0,
  }));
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