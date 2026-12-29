# MCPDash (v0.3.0)

AI-controlled Geometry Dash level editor via the **Model Context Protocol (MCP)**.
Connects any Streamable HTTP MCP client (such as Claude) to Geometry Dash (Geode 6.2.0 / GD 2.2091) through a Cloudflare Worker + Durable Object relay.

```text
AI Client (Claude / MCP)
   │  POST /mcp/<BRIDGE_KEY>
   ▼
Cloudflare Worker + Durable Object (index.js)
   │  POST /game  (Authorization: Bearer <BRIDGE_KEY>)
   ▼
Geode Mod v0.3.0 in Geometry Dash (Bridge.cpp → GameState.cpp → Editor* modules)
```

---

## Project Layout

| File | Purpose |
| --- | --- |
| `index.js` | Cloudflare Worker MCP server (35 tools, Zod validation, Durable Object FIFO queue) |
| `wrangler.jsonc` | Cloudflare Workers configuration (`main: "index.js"`, `BRIDGE` Durable Object) |
| `test.mjs` | Automated relay integration tests covering all 35 tools, validation, concurrency, and auth |
| `Bridge.cpp` | Polls `POST /game` on the main thread while `LevelEditorLayer` is active |
| `GameState.hpp` / `GameState.cpp` | Central command dispatcher, rich `get_editor_state`, `get_capabilities`, and `nudgeSelectionRight` |
| `EditorInternal.hpp` | Shared context lookup, serialization, property application, and response builders |
| `EditorObjects.cpp` | Object creation, batch creation, editing, removal, selection, copy/paste, duplicate |
| `EditorConfig.cpp` | Groups, inspect values, copy values, paste state, color inspection, copy/paste color, color channel editing |
| `EditorGeometry.cpp` | Rotate, scale, flip, slopes, and snap/free-move/custom-grid controls |
| `EditorControls.cpp` | Swipe, layer navigation, zoom, viewport movement, playtest, pause menu, editor settings, undo/redo |
| `main.cpp` | Adds **Inspect** and **Nudge >** buttons to `EditorPauseLayer` |
| `CMakeLists.txt` | CMake build configuration for Geode 6.2.0 |
| `mod.json` | Geode mod manifest (`v0.3.0`, GD `2.2091`, Android & Windows) |
| `.github/workflows/build.yml` | GitHub Actions workflow building Android64 + Android32 `.geode` package and deploying the relay |

---

## MCP Tool Inventory (35 Tools)

### Editor State & Capabilities
| Tool | Description | Verification Status |
| --- | --- | --- |
| `get_editor_state` | Level name, object/selected counts, layer, playback/pause state, viewport/zoom, settings, undo/redo counts, paged objects | Relay tested; C++ CI build-verified; live in-game pending |
| `get_capabilities` | Mod version, active editor status, tool list, and known API limitations | Relay tested; C++ CI build-verified; live in-game pending |

### Object Creation, Editing & Removal
| Tool | Key Parameters | Notes |
| --- | --- | --- |
| `add_object` | `objectId`, `x`, `y`, optional transform/layers/groups/colors/flags | Preserves backward compatibility with v0.2.0 |
| `add_objects` | `objects` (1–100 items) | Batch creation with per-item error reporting |
| `edit_objects` | optional `uids`, `x/y` or `dx/dy`, transform/layers/groups/colors/flags | Reports `appliedFields` and `unsupportedFields` (`objectId`) |
| `move_selected` | `dx`, `dy` | Backward-compatible alias for moving selection |
| `remove_objects` | `confirm: true`, optional `uids`, optional `deleteAll` | Requires explicit confirmation |
| `delete_selected` | `confirm: true` | Backward-compatible delete command |

### Selection & Clipboard
| Tool | Key Parameters |
| --- | --- |
| `select_objects` | `uids`, `all`, `add`, `objectIds`, `objectType`, `layer`, `groupId`, `rect` |
| `deselect_all` | none |
| `copy_objects` | optional `uids`, `withColor` (uses native `EditorUI::copyObjects`) |
| `paste_objects` | `withColor`, `offsetX`, `offsetY`, `repeat` (1–20, uses native `EditorUI::pasteObjects`) |
| `duplicate_selected` | none (native `EditorUI::onDuplicate`) |

### Groups, Values, State & Colors
| Tool | Key Parameters |
| --- | --- |
| `edit_groups` | `action` (`inspect`/`add`/`remove`/`replace`/`clear`), optional `uids`, `groupIds`, `groupParent`, `linkedGroup` |
| `inspect_object_values` | optional `uid` |
| `copy_values` | optional `uid` (invokes native `EditorUI::onCopyState` + stores snapshot) |
| `paste_state` | optional `sourceUid`, `uids`, `scope` (`transform`/`layers`/`flags`/`groups`/`colors`/`all`) |
| `inspect_colors` | optional `uids`, optional `channelId` (1–1012) |
| `copy_color` | optional `uid` |
| `paste_color` | optional `sourceUid` (native `pasteColorState`), `uids`, `baseColorId`, `detailColorId`, `baseOpacity`, `detailOpacity` |
| `edit_color_channel` | `channelId`, `r`, `g`, `b`, `opacity`, `blending`, `copyId`, `copyOpacity` |

### Geometry & Snap
| Tool | Key Parameters |
| --- | --- |
| `rotate_objects` | `angle`, `relative`, optional `pivotX`/`pivotY`, optional `uids` |
| `scale_objects` | `scaleX`, optional `scaleY`, `relative`, optional `pivotX`/`pivotY`, optional `uids` |
| `flip_objects` | `flipX`, `flipY`, optional `uids` |
| `set_slope` | `action` (`inspect`/`create`/`modify`/`replace`), optional `uids`, `objectId`, `x`, `y`, object props |
| `set_snap` | optional `toggleSnap`, `freeMove`, `customGridEnabled`, `customGridSize` |

### Navigation, Viewport, Playtesting, Settings & History
| Tool | Key Parameters |
| --- | --- |
| `swipe_control` | optional `enabled`, `toX`, `toY` |
| `go_to_layer` | `mode` (`inspect`/`set`/`base`/`free`/`previous`), optional `layer` (-1 for All) |
| `set_zoom` | `action` (`get`/`in`/`out`/`set`/`reset`), optional `zoom` (0.1–4.0) |
| `move_viewport` | optional `x`/`y` (world center) or `dx`/`dy` (relative) |
| `playtest_control` | `action` (`status`/`start`/`stop`/`pause`) |
| `pause_menu_control` | `action` (`status`/`open`/`resume`) — destructive exit/delete actions omitted |
| `editor_settings` | `showGrid`, `hideGridOnPlay`, `layerLockingEnabled`, `lockActiveLayer`, `unlockAllLayers`, `keepEditorLayer`, `showGround`, `previewMode`, `customGridEnabled`, `customGridSize`, `showUI`, `toggleObjectInfoLabel` |
| `undo_action` | none (native `LevelEditorLayer::undoLastAction`) |
| `redo_action` | none (native `LevelEditorLayer::redoLastAction`) |

---

## Known Limitations

- **`GameObject::m_objectID` cannot be safely mutated in place.** To change a slope variant, use `set_slope` with `action: "replace"` (creates the new object preserving properties, groups, and colors, then removes the old one via undoable `removeObject`).
- **Destructive pause-menu actions** (exit without save, delete level) are intentionally not exposed.
- **Unverified `GameVariable` IDs** are not hardcoded; `editor_settings` and `set_snap` only expose fields and methods verified directly in Geode 6.2.0 / GD 2.2091 `GeometryDash.bro`.
- **Verification boundary:** Relay tests run locally against `wrangler dev --local` with a simulated game loop; C++ compilation is verified on Android64 and Android32 via GitHub Actions. Live in-game behavior should be verified on your Geometry Dash device after installing the generated `.geode` artifact.

---

## Build & Deploy

### Relay Local Test
```bash
npm install --no-audit --no-fund
npx wrangler deploy --dry-run
npx wrangler dev --var BRIDGE_KEY:test-key-0123456789 --local
# In another shell:
node test.mjs
```

### GitHub Actions Secrets
Set these under **Settings → Secrets and variables → Actions**:
- `CLOUDFLARE_API_TOKEN`
- `CLOUDFLARE_ACCOUNT_ID`
- `BRIDGE_KEY` (16+ alphanumeric characters)

### Install on Android (Geode)
1. Download `geode-package` (or `geode-build-android64`) from the GitHub Actions run.
2. Unzip it and copy the `.geode` file into:
   `/storage/emulated/0/Android/media/com.geode.launcher/game/geode/mods/`
3. In Geometry Dash → **Geode → Mods → MCPDash → Settings**:
   - **Allow AI control:** ON
   - **Relay URL:** `https://mcpdash-relay.<YOUR-SUBDOMAIN>.workers.dev`
   - **Secret key:** your `BRIDGE_KEY`
4. In your MCP client, connect to:
   `https://mcpdash-relay.<YOUR-SUBDOMAIN>.workers.dev/mcp/<YOUR-BRIDGE-KEY>`
