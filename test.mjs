// Run against `wrangler dev --var BRIDGE_KEY:test-key-0123456789` (fake game included).
import assert from "node:assert/strict";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StreamableHTTPClientTransport } from "@modelcontextprotocol/sdk/client/streamableHttp.js";
const base = "http://127.0.0.1:8787", key = "test-key-0123456789";

let running = true, report = {};
const game = (async () => {
  while (running) {
    const r = await (await fetch(`${base}/game`, { method: "POST", headers: { authorization: `Bearer ${key}` }, body: JSON.stringify(report) })).json();
    report = r.command ? { id: r.command.id, result: { ok: true, echo: r.command } } : {};
    await new Promise((f) => setTimeout(f, 100));
  }
})();

const client = new Client({ name: "test", version: "1" });
await client.connect(new StreamableHTTPClientTransport(new URL(`${base}/mcp/${key}`)));
assert.equal((await client.listTools()).tools.length, 5);
const call = (name, args) => client.callTool({ name, arguments: args });
const moved = await call("move_selected", { dx: 30, dy: 0 });
assert.equal(JSON.parse(moved.content[0].text).echo.args.dx, 30);
const many = await Promise.all([1, 2, 3].map((x) => call("add_object", { objectId: 1, x, y: 15 })));
assert.deepEqual(many.map((m) => JSON.parse(m.content[0].text).echo.args.x), [1, 2, 3]);
assert.ok((await call("delete_selected", {})).isError, "delete needs confirm");
assert.equal((await fetch(`${base}/game`, { method: "POST", body: "{}" })).status, 401);
assert.equal((await fetch(`${base}/mcp/wrong`, { method: "POST" })).status, 404);
running = false; await game; await client.close();
console.log("all relay tests passed");
