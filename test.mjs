// Run against `wrangler dev --var BRIDGE_KEY:test-key-0123456789 --local` (fake game loop included).
import assert from "node:assert/strict";
import { Client } from "@modelcontextprotocol/sdk/client/index.js";
import { StreamableHTTPClientTransport } from "@modelcontextprotocol/sdk/client/streamableHttp.js";

const base = "http://127.0.0.1:8787";
const key = "test-key-0123456789";

let running = true;
let report = {};
const received = [];
const game = (async () => {
  while (running) {
    const res = await fetch(`${base}/game`, {
      method: "POST",
      headers: { authorization: `Bearer ${key}` },
      body: JSON.stringify(report),
    });
    const r = await res.json();
    if (r.command) {
      received.push(r.command);
      report = { id: r.command.id, result: { ok: true, tool: r.command.tool, echo: r.command } };
    } else {
      report = {};
    }
    await new Promise((f) => setTimeout(f, 50));
  }
})();

const client = new Client({ name: "mcpdash-test", version: "0.3.0" });
await client.connect(new StreamableHTTPClientTransport(new URL(`${base}/mcp/${key}`)));

const expectedTools = [
  "get_editor_state", "get_capabilities",
  "add_object", "add_objects", "edit_objects", "move_selected",
  "remove_objects", "delete_selected", "select_objects", "deselect_all",
  "copy_objects", "paste_objects", "duplicate_selected",
  "edit_groups", "inspect_object_values", "copy_values", "paste_state",
  "inspect_colors", "copy_color", "paste_color", "edit_color_channel",
  "rotate_objects", "scale_objects", "flip_objects", "set_slope", "set_snap",
  "swipe_control", "go_to_layer", "set_zoom", "move_viewport",
  "playtest_control", "pause_menu_control", "editor_settings",
  "undo_action", "redo_action",
];

const listed = (await client.listTools()).tools;
const toolNames = listed.map((t) => t.name);
assert.equal(toolNames.length, expectedTools.length, `Expected ${expectedTools.length} tools, got ${toolNames.length}`);
for (const name of expectedTools) {
  assert.ok(toolNames.includes(name), `Missing tool: ${name}`);
}

const call = (name, args = {}) => client.callTool({ name, arguments: args });
const parse = (res) => JSON.parse(res.content[0].text);

// 1. State & capabilities
assert.equal(parse(await call("get_editor_state", { offset: 0, limit: 10 })).ok, true);
assert.equal(parse(await call("get_capabilities")).ok, true);

// 2. Object creation (single + batch) & validation
assert.equal(parse(await call("add_object", { objectId: 1, x: 30, y: 15, rotation: 90, groups: [1, 2] })).echo.args.objectId, 1);
assert.ok((await call("add_object", { objectId: 99999, x: 0, y: 0 })).isError, "invalid objectId should fail");
assert.equal(
  parse(await call("add_objects", { objects: [{ objectId: 1, x: 0, y: 0 }, { objectId: 8, x: 30, y: 0 }] })).echo.args.objects.length,
  2,
);
assert.ok((await call("add_objects", { objects: [] })).isError, "empty batch should fail");

// 3. Edit, move, remove, select, deselect
assert.equal(parse(await call("move_selected", { dx: 30, dy: 0 })).echo.args.dx, 30);
assert.equal(parse(await call("edit_objects", { uids: [10], scaleX: 1.5, flags: { hide: true } })).ok, true);
assert.ok((await call("delete_selected", {})).isError, "delete_selected requires confirm");
assert.ok((await call("remove_objects", {})).isError, "remove_objects requires confirm");
assert.equal(parse(await call("remove_objects", { confirm: true, uids: [10] })).ok, true);
assert.equal(parse(await call("select_objects", { groupId: 3, add: true })).ok, true);
assert.equal(parse(await call("deselect_all")).ok, true);

// 4. Copy / paste / duplicate
assert.equal(parse(await call("copy_objects", { withColor: true })).ok, true);
assert.equal(parse(await call("paste_objects", { offsetX: 30, repeat: 3 })).echo.args.repeat, 3);
assert.equal(parse(await call("duplicate_selected")).ok, true);

// 5. Groups, values, state, colors
assert.equal(parse(await call("edit_groups", { action: "add", groupIds: [5, 6] })).ok, true);
assert.ok((await call("edit_groups", { action: "invalid" })).isError, "invalid group action should fail");
assert.equal(parse(await call("inspect_object_values", { uid: 1 })).ok, true);
assert.equal(parse(await call("copy_values", { uid: 1 })).ok, true);
assert.equal(parse(await call("paste_state", { scope: ["layers", "colors"] })).ok, true);
assert.equal(parse(await call("inspect_colors", { channelId: 1 })).ok, true);
assert.equal(parse(await call("copy_color", { uid: 1 })).ok, true);
assert.equal(parse(await call("paste_color", { baseColorId: 2, baseOpacity: 0.8 })).ok, true);
assert.equal(parse(await call("edit_color_channel", { channelId: 1, r: 255, g: 120, b: 0, blending: true })).ok, true);
assert.ok((await call("edit_color_channel", { channelId: 1, r: 300 })).isError, "r > 255 should fail");

// 6. Geometry, slopes, snap
assert.equal(parse(await call("rotate_objects", { angle: 45, relative: true })).ok, true);
assert.equal(parse(await call("scale_objects", { scaleX: 1.25 })).ok, true);
assert.equal(parse(await call("flip_objects", { flipX: true })).ok, true);
assert.equal(parse(await call("set_slope", { action: "create", objectId: 289, x: 60, y: 15 })).ok, true);
assert.equal(parse(await call("set_snap", { freeMove: true, customGridSize: 15 })).ok, true);

// 7. Navigation, viewport, playtest, pause, settings, undo/redo
assert.equal(parse(await call("swipe_control", { enabled: true })).ok, true);
assert.equal(parse(await call("go_to_layer", { mode: "set", layer: 2 })).ok, true);
assert.equal(parse(await call("set_zoom", { action: "set", zoom: 0.5 })).ok, true);
assert.ok((await call("set_zoom", { action: "set", zoom: 99 })).isError, "zoom > 4 should fail");
assert.equal(parse(await call("move_viewport", { dx: 120, dy: 0 })).ok, true);
assert.equal(parse(await call("playtest_control", { action: "status" })).ok, true);
assert.equal(parse(await call("pause_menu_control", { action: "status" })).ok, true);
assert.equal(parse(await call("editor_settings", { showGrid: true, previewMode: false })).ok, true);
assert.equal(parse(await call("undo_action")).ok, true);
assert.equal(parse(await call("redo_action")).ok, true);

// 8. Concurrent queueing check
const many = await Promise.all([1, 2, 3].map((x) => call("add_object", { objectId: 1, x, y: 15 })));
assert.deepEqual(many.map((m) => parse(m).echo.args.x), [1, 2, 3]);

// 9. Auth & HTTP method checks
assert.equal((await fetch(`${base}/game`, { method: "POST", body: "{}" })).status, 401);
assert.equal((await fetch(`${base}/mcp/wrong`, { method: "POST" })).status, 404);
assert.equal((await fetch(`${base}/mcp/${key}`, { method: "GET" })).status, 405);

running = false;
await game;
await client.close();
console.log(`all ${expectedTools.length}-tool relay tests passed (${received.length} commands dispatched)`);
