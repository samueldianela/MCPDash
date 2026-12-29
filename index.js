import { DurableObject } from "cloudflare:workers";
import { McpServer } from "@modelcontextprotocol/sdk/server/mcp.js";
import { WebStandardStreamableHTTPServerTransport } from "@modelcontextprotocol/sdk/server/webStandardStreamableHttp.js";
import { z } from "zod";

const WAIT_MS = 60_000;
const MAX_QUEUE = 20;

// One FIFO queue between AI tool calls and the Geometry Dash mod, which polls /game.
export class Bridge extends DurableObject {
  queue = [];
  waiting = new Map();

  run(tool, args) {
    if (this.queue.length >= MAX_QUEUE) {
      return { ok: false, tool, error: "queue_full", message: "Too many pending editor commands. Wait for the game to catch up." };
    }
    const id = crypto.randomUUID();
    this.queue.push({ id, tool, args });
    return new Promise((resolve) => {
      const timer = setTimeout(() => {
        const i = this.queue.findIndex((c) => c.id === id);
        if (i >= 0) this.queue.splice(i, 1); // never run it late
        this.waiting.delete(id);
        resolve({
          ok: false,
          tool,
          error: i >= 0
            ? "game_not_responding: open the level editor with MCPDash enabled, then retry"
            : "sent_but_unconfirmed: check get_editor_state before retrying",
        });
      }, WAIT_MS);
      this.waiting.set(id, (result) => {
        clearTimeout(timer);
        resolve(result);
      });
    });
  }

  poll({ id, result }) {
    if (id) {
      this.waiting.get(id)?.(result);
      this.waiting.delete(id);
    }
    return { command: this.queue.shift() ?? null };
  }
}

// Reusable Zod fragments
const coord = z.number().finite().min(-1e6).max(1e6);
const objId = z.number().int().min(1).max(10000);
const uid = z.number().int();
const uidList = z.array(uid).min(1).max(500);
const groupId = z.number().int().min(1).max(9999);
const groupList = z.array(groupId).max(10);
const layerNum = z.number().int().min(-1).max(9999);
const colorChannelId = z.number().int().min(1).max(1012);
const byte = z.number().int().min(0).max(255);
const opacity = z.number().finite().min(0).max(1);
const scaleVal = z.number().finite().min(0.05).max(20);
const angleVal = z.number().finite().min(-3600).max(3600);

const objectFlagsSchema = z.object({
  dontFade: z.boolean().optional(),
  dontEnter: z.boolean().optional(),
  hide: z.boolean().optional(),
  noTouch: z.boolean().optional(),
  highDetail: z.boolean().optional(),
  passable: z.boolean().optional(),
  nonStickX: z.boolean().optional(),
  nonStickY: z.boolean().optional(),
  iceBlock: z.boolean().optional(),
  gripSlope: z.boolean().optional(),
  scaleStick: z.boolean().optional(),
  noEffects: z.boolean().optional(),
  groupParent: z.boolean().optional(),
  linkedGroup: z.number().int().min(0).max(9999).optional(),
}).strict();

const objectPropsSchema = {
  rotation: angleVal.optional(),
  scaleX: scaleVal.optional(),
  scaleY: scaleVal.optional(),
  flipX: z.boolean().optional(),
  flipY: z.boolean().optional(),
  editorLayer: layerNum.optional(),
  editorLayer2: layerNum.optional(),
  zLayer: z.number().int().min(-5).max(11).optional(),
  zOrder: z.number().int().min(-1000).max(1000).optional(),
  baseColorId: z.number().int().min(0).max(1012).optional(),
  detailColorId: z.number().int().min(0).max(1012).optional(),
  groups: groupList.optional(),
  flags: objectFlagsSchema.optional(),
};

const batchObjectSchema = z.object({
  objectId: objId,
  x: coord,
  y: coord,
  ...objectPropsSchema,
}).strict();

// Tool registry organized by category. Format: [description, inputSchema, options]
const TOOLS = {
  // --- 1. Editor State & Capabilities ---
  get_editor_state: [
    "Inspect level name, object count, selection, current layer, playback/pause state, viewport/zoom, editor settings, undo/redo counts, and a page of objects.",
    {
      offset: z.number().int().min(0).default(0),
      limit: z.number().int().min(1).max(100).default(30),
      selectedOnly: z.boolean().default(false),
    },
    { readOnlyHint: true },
  ],
  get_capabilities: [
    "Return mod version, whether the editor is active, available MCP tool names, and known Geometry Dash API limitations.",
    {},
    { readOnlyHint: true },
  ],

  // --- 2. Object Creation ---
  add_object: [
    "Create one Geometry Dash object (block=1, spike=8, slope=289, etc.). One grid cell is 30 units. Supports rotation, scale, flip, layers, groups, colors, and flags.",
    {
      objectId: objId,
      x: coord,
      y: coord,
      ...objectPropsSchema,
    },
  ],
  add_objects: [
    "Create 1 to 100 Geometry Dash objects in a single batch call. Returns created object metadata and per-item errors.",
    {
      objects: z.array(batchObjectSchema).min(1).max(100),
    },
  ],

  // --- 3. Object Editing & Removal ---
  edit_objects: [
    "Modify properties of selected objects or specified uids (position x/y or relative dx/dy, rotation, scale, flip, layers, zOrder, groups, colors, flags). Reports applied and unsupported fields.",
    {
      uids: uidList.optional(),
      x: coord.optional(),
      y: coord.optional(),
      dx: coord.optional(),
      dy: coord.optional(),
      ...objectPropsSchema,
    },
  ],
  move_selected: [
    "Move the currently selected objects by relative dx, dy units (30 = one grid cell).",
    { dx: coord, dy: coord },
  ],
  remove_objects: [
    "Delete selected objects, specified uids, or the entire level (deleteAll: true). Requires confirm: true.",
    {
      confirm: z.literal(true),
      uids: uidList.optional(),
      deleteAll: z.boolean().optional(),
    },
    { destructiveHint: true },
  ],
  delete_selected: [
    "Delete the currently selected objects. Ask the user first, then pass confirm: true.",
    { confirm: z.literal(true) },
    { destructiveHint: true },
  ],

  // --- 4. Object Selection ---
  select_objects: [
    "Select objects by uids, all: true, or filter criteria (objectIds, objectType, layer, groupId, rect). Set add: true to extend selection.",
    {
      uids: uidList.optional(),
      all: z.boolean().optional(),
      add: z.boolean().default(false),
      objectIds: z.array(objId).min(1).max(100).optional(),
      objectType: z.number().int().min(0).max(100).optional(),
      layer: layerNum.optional(),
      groupId: groupId.optional(),
      rect: z.object({
        minX: coord,
        minY: coord,
        maxX: coord,
        maxY: coord,
      }).strict().optional(),
    },
  ],
  deselect_all: [
    "Clear the current selection without deleting any objects.",
    {},
  ],

  // --- 5. Copy, Paste & Duplicate ---
  copy_objects: [
    "Copy selected objects (or specified uids) using the native Geometry Dash editor clipboard, preserving groups, properties, relative positions, and optionally colors.",
    {
      uids: uidList.optional(),
      withColor: z.boolean().default(true),
    },
  ],
  paste_objects: [
    "Paste objects from the native editor clipboard with optional offset and repeat count.",
    {
      withColor: z.boolean().default(true),
      offsetX: coord.default(0),
      offsetY: coord.default(0),
      repeat: z.number().int().min(1).max(20).default(1),
    },
  ],
  duplicate_selected: [
    "Invoke native editor duplicate on the currently selected objects.",
    {},
  ],

  // --- 6. Groups ---
  edit_groups: [
    "Inspect, add, remove, replace, or clear group IDs (and groupParent/linkedGroup) on selected objects or specified uids.",
    {
      action: z.enum(["inspect", "add", "remove", "replace", "clear"]).default("inspect"),
      uids: uidList.optional(),
      groupIds: z.array(groupId).max(10).optional(),
      groupParent: z.boolean().optional(),
      linkedGroup: z.number().int().min(0).max(9999).optional(),
    },
  ],

  // --- 7. Copy Values & Paste State ---
  inspect_object_values: [
    "Inspect all editable properties, groups, color assignments, and flags of a single object (by uid or first selected).",
    { uid: uid.optional() },
    { readOnlyHint: true },
  ],
  copy_values: [
    "Copy an object's state using the native editor Copy State mechanism and store a full snapshot for inspection and paste_state.",
    { uid: uid.optional() },
  ],
  paste_state: [
    "Apply copied state (or state from sourceUid) to selected or target uids with explicit scope: transform, layers, flags, groups, colors, or all.",
    {
      sourceUid: uid.optional(),
      uids: uidList.optional(),
      scope: z.array(z.enum(["transform", "layers", "flags", "groups", "colors", "all"])).min(1).optional(),
    },
  ],

  // --- 8. Color Management ---
  inspect_colors: [
    "Inspect object color slot assignments (baseColor/detailColor) and/or a specific level ColorAction channel configuration.",
    {
      uids: uidList.optional(),
      channelId: colorChannelId.optional(),
    },
    { readOnlyHint: true },
  ],
  copy_color: [
    "Copy base and detail color assignments (including opacity/HSV metadata) from a source object.",
    { uid: uid.optional() },
  ],
  paste_color: [
    "Apply color assignments to selected or target uids using sourceUid (native pasteColorState), explicit channel IDs/opacity, or last copy_color.",
    {
      sourceUid: uid.optional(),
      uids: uidList.optional(),
      baseColorId: z.number().int().min(0).max(1012).optional(),
      detailColorId: z.number().int().min(0).max(1012).optional(),
      baseOpacity: opacity.optional(),
      detailOpacity: opacity.optional(),
    },
  ],
  edit_color_channel: [
    "Edit a level color channel (ColorAction) directly: RGB (0-255), opacity (0-1), blending, copyId, copyOpacity.",
    {
      channelId: colorChannelId,
      r: byte.optional(),
      g: byte.optional(),
      b: byte.optional(),
      opacity: opacity.optional(),
      blending: z.boolean().optional(),
      copyId: z.number().int().min(0).max(1012).optional(),
      copyOpacity: z.boolean().optional(),
    },
  ],

  // --- 9. Geometry & Transformations ---
  rotate_objects: [
    "Rotate selected objects (or specified uids) around an explicit pivot or the group center while preserving relative positions.",
    {
      angle: angleVal,
      relative: z.boolean().default(true),
      pivotX: coord.optional(),
      pivotY: coord.optional(),
      uids: uidList.optional(),
    },
  ],
  scale_objects: [
    "Scale selected objects (or specified uids) either absolutely or relative to a pivot.",
    {
      scaleX: scaleVal,
      scaleY: scaleVal.optional(),
      relative: z.boolean().default(false),
      pivotX: coord.optional(),
      pivotY: coord.optional(),
      uids: uidList.optional(),
    },
  ],
  flip_objects: [
    "Flip selected objects (or specified uids) horizontally and/or vertically using native editor flip commands.",
    {
      flipX: z.boolean().default(false),
      flipY: z.boolean().default(false),
      uids: uidList.optional(),
    },
  ],
  set_slope: [
    "Inspect, create, orient, or replace Geometry Dash slope objects (preserves position, layers, groups, colors, and flags when replacing variant).",
    {
      action: z.enum(["inspect", "create", "modify", "replace"]).default("inspect"),
      uids: uidList.optional(),
      objectId: objId.optional(),
      x: coord.optional(),
      y: coord.optional(),
      ...objectPropsSchema,
    },
  ],
  set_snap: [
    "Control editor snapping, free-move mode, and custom grid size independently from object coordinates.",
    {
      toggleSnap: z.boolean().optional(),
      freeMove: z.boolean().optional(),
      customGridEnabled: z.boolean().optional(),
      customGridSize: z.number().finite().min(1).max(120).optional(),
    },
  ],

  // --- 10. Editor Navigation & Viewport ---
  swipe_control: [
    "Inspect or toggle editor swipe mode, or invoke swipeToPosition(toX, toY).",
    {
      enabled: z.boolean().optional(),
      toX: coord.optional(),
      toY: coord.optional(),
    },
  ],
  go_to_layer: [
    "Inspect or switch the active editor layer (set layer number, -1 for All, base, free, or previous).",
    {
      mode: z.enum(["inspect", "set", "base", "free", "previous"]).default("inspect"),
      layer: layerNum.optional(),
    },
  ],
  set_zoom: [
    "Inspect or change editor viewport zoom (in, out, set, reset, get) without modifying level geometry.",
    {
      action: z.enum(["get", "in", "out", "set", "reset"]).default("get"),
      zoom: z.number().finite().min(0.1).max(4).optional(),
    },
  ],
  move_viewport: [
    "Move the editor camera independently of objects using relative dx/dy or absolute world center x/y. Returns visible region bounds.",
    {
      x: coord.optional(),
      y: coord.optional(),
      dx: coord.optional(),
      dy: coord.optional(),
    },
  ],

  // --- 11. Playtesting & Pause Menu ---
  playtest_control: [
    "Inspect, start, stop, or pause Geometry Dash editor playtesting.",
    {
      action: z.enum(["status", "start", "stop", "pause"]).default("status"),
    },
  ],
  pause_menu_control: [
    "Inspect, open, or resume the editor pause menu. Destructive exit/delete actions are intentionally disabled.",
    {
      action: z.enum(["status", "open", "resume"]).default("status"),
    },
  ],

  // --- 12. Editor Settings ---
  editor_settings: [
    "Inspect or update real Geometry Dash editor settings exposed by LevelEditorLayer/EditorUI.",
    {
      showGrid: z.boolean().optional(),
      hideGridOnPlay: z.boolean().optional(),
      layerLockingEnabled: z.boolean().optional(),
      lockActiveLayer: z.boolean().optional(),
      unlockAllLayers: z.boolean().optional(),
      keepEditorLayer: z.boolean().optional(),
      showGround: z.boolean().optional(),
      previewMode: z.boolean().optional(),
      customGridEnabled: z.boolean().optional(),
      customGridSize: z.number().finite().min(1).max(120).optional(),
      showUI: z.boolean().optional(),
      toggleObjectInfoLabel: z.boolean().optional(),
    },
  ],

  // --- 13. Native Undo & Redo ---
  undo_action: [
    "Undo the previous editor action using Geometry Dash's native undo history.",
    {},
  ],
  redo_action: [
    "Redo a previously undone editor action using Geometry Dash's native redo history.",
    {},
  ],
};

function buildServer(bridge) {
  const server = new McpServer({ name: "mcpdash", version: "0.3.0" });
  for (const [name, [description, inputSchema, opts]] of Object.entries(TOOLS)) {
    server.registerTool(
      name,
      {
        description,
        inputSchema,
        annotations: {
          readOnlyHint: Boolean(opts?.readOnlyHint),
          destructiveHint: Boolean(opts?.destructiveHint),
        },
      },
      async (args) => {
        const result = await bridge.run(name, args);
        return {
          content: [{ type: "text", text: JSON.stringify(result) }],
          isError: !result?.ok,
        };
      },
    );
  }
  return server;
}

function same(a, b) {
  const x = new TextEncoder().encode(a);
  const y = new TextEncoder().encode(b);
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
      const transport = new WebStandardStreamableHTTPServerTransport({
        sessionIdGenerator: undefined,
        enableJsonResponse: true,
      });
      await buildServer(bridge).connect(transport);
      return transport.handleRequest(request);
    }
    return new Response(null, { status: 404 });
  },
};
