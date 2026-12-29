import { DurableObject } from "cloudflare:workers";
import { McpServer } from "@modelcontextprotocol/sdk/server/mcp.js";
import { WebStandardStreamableHTTPServerTransport } from "@modelcontextprotocol/sdk/server/webStandardStreamableHttp.js";
import { z } from "zod";

const WAIT_MS = 60_000;

// One queue between AI tool calls and the game, which polls.
export class Bridge extends DurableObject {
  queue = [];
  waiting = new Map();

  run(tool, args) {
    if (this.queue.length >= 20) return { ok: false, error: "queue_full" };
    const id = crypto.randomUUID();
    this.queue.push({ id, tool, args });
    return new Promise((resolve) => {
      const timer = setTimeout(() => {
        const i = this.queue.findIndex((c) => c.id === id);
        if (i >= 0) this.queue.splice(i, 1); // never run it late
        this.waiting.delete(id);
        resolve({ ok: false, error: i >= 0
          ? "game_not_responding: open the level editor with MCPDash enabled, then retry"
          : "sent_but_unconfirmed: check get_editor_state before retrying" });
      }, WAIT_MS);
      this.waiting.set(id, (result) => { clearTimeout(timer); resolve(result); });
    });
  }

  poll({ id, result }) {
    if (id) { this.waiting.get(id)?.(result); this.waiting.delete(id); }
    return { command: this.queue.shift() ?? null };
  }
}

const coord = z.number().min(-1e6).max(1e6);
const TOOLS = {
  get_editor_state: ["Level name, object count and a page of objects (uid, objectId, x, y). Call this before editing.",
    { offset: z.number().int().min(0).default(0), limit: z.number().int().min(1).max(100).default(30), selectedOnly: z.boolean().default(false) }],
  add_object: ["Place one object. objectId is the GD object ID (1 is the basic block). One grid cell is 30 units.",
    { objectId: z.number().int().min(1).max(10000), x: coord, y: coord }],
  select_objects: ["Replace the selection with the objects that have these uids.",
    { uids: z.array(z.number().int()).min(1).max(200) }],
  move_selected: ["Move the selected objects by dx, dy units (30 = one grid cell).",
    { dx: coord, dy: coord }],
  delete_selected: ["Delete the selected objects. Ask the user first, then pass confirm: true.",
    { confirm: z.literal(true) }],
};

function buildServer(bridge) {
  const server = new McpServer({ name: "mcpdash", version: "0.2.0" });
  for (const [name, [description, inputSchema]] of Object.entries(TOOLS)) {
    server.registerTool(name, { description, inputSchema, annotations: {
      readOnlyHint: name === "get_editor_state", destructiveHint: name === "delete_selected" } },
      async (args) => {
        const result = await bridge.run(name, args);
        return { content: [{ type: "text", text: JSON.stringify(result) }], isError: !result?.ok };
      });
  }
  return server;
}

function same(a, b) {
  const x = new TextEncoder().encode(a), y = new TextEncoder().encode(b);
  return x.length === y.length && crypto.subtle.timingSafeEqual(x, y);
}

export default {
  async fetch(request, env) {
    const key = env.BRIDGE_KEY;
    if (!key || key.length < 16) return new Response("Set BRIDGE_KEY (16+ characters)", { status: 500 });
    const path = new URL(request.url).pathname;
    const bridge = env.BRIDGE.get(env.BRIDGE.idFromName("main"));

    if (path === "/game" && request.method === "POST") {
      if (!same(request.headers.get("authorization") ?? "", `Bearer ${key}`)) return new Response(null, { status: 401 });
      const body = await request.json().catch(() => null);
      return body ? Response.json(await bridge.poll(body)) : new Response(null, { status: 400 });
    }
    if (same(path, `/mcp/${key}`)) {
      if (request.method !== "POST") return new Response(null, { status: 405 });
      const transport = new WebStandardStreamableHTTPServerTransport({ sessionIdGenerator: undefined, enableJsonResponse: true });
      await buildServer(bridge).connect(transport);
      return transport.handleRequest(request);
    }
    return new Response(null, { status: 404 });
  },
};
