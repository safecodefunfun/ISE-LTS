import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StdioClientTransport } from "@modelcontextprotocol/sdk/client/stdio.js";
import path from "node:path";
import { fileURLToPath } from "node:url";

const here = path.dirname(fileURLToPath(import.meta.url));
const project = path.resolve(here, "../examples/blinky/blinky.ilsproj");

const transport = new StdioClientTransport({
  command: process.execPath,
  args: [path.join(here, "server.mjs")],
});
const client = new Client({ name: "ise-lts-test", version: "0.0.1" });
await client.connect(transport);

const { tools } = await client.listTools();
console.log("TOOLS:", tools.map((t) => t.name).join(", "));

console.log("\n--- build_project ---");
const build = await client.callTool({ name: "build_project", arguments: { project } });
const buildResult = JSON.parse(build.content[0].text);
console.log(JSON.stringify({ ...buildResult, logTail: buildResult.logTail?.split("\n").slice(-4).join("\n") }, null, 2));

console.log("\n--- get_build_status ---");
const status = await client.callTool({ name: "get_build_status", arguments: { project } });
console.log(status.content[0].text);

console.log("\n--- get_report (head) ---");
const report = await client.callTool({ name: "get_report", arguments: { project } });
console.log(report.content[0].text.split("\n").slice(0, 8).join("\n"));

console.log("\n--- detect_board (no board expected) ---");
const detect = await client.callTool({ name: "detect_board", arguments: {} });
console.log(detect.content[0].text);

await client.close();
if (!buildResult.ok) process.exit(1);
console.log("\nMCP LOOP OK");