# Agent tools in VaCuus 2.0

An agent can edit RML or TSX, capture a screen, exercise its controls and verify the result in a running development game. Use a matching [Preview build](preview.md) and plugin. The commands below run from the plugin root.

## Keep Preview warm

```sh
V=Intermediate/Preview/vacuus
"$V" serve <<'REQUESTS'
{"id":1,"args":["Content/DevUI/SummitOps/ops.rml","--out","Saved/map.png","--size","1600x900"]}
{"id":2,"args":["Content/DevUI/SummitOps/ops.rml","--out","Saved/gear.png","--size","1600x900","--scenario","Web/apps/summit-ops/drag.json"]}
REQUESTS
```

Keep stdin open between edits. Each JSON line gets one response with the request `id`, `ok`, the sidecar `report` and a `workerPid` when rendered. Accept an image only if its current report succeeded. Closing stdin stops the process.

The worker retains its process, window, GPU context and shaders for a given root and pixel size. A change to either replaces the worker. Each capture reloads files, font faces, scripts and models, so a failed run cannot leave old document state in the next image. `preview --watch` uses the same worker. Video is a separate one-shot command. Use `serve` only with trusted local inputs, as each request can choose output files.

## Connect an MCP client

Run a development game with a short session name. A session can contain lowercase ASCII letters, digits, underscores and hyphens, up to 48 characters.

```sh
"$UE_EDITOR" "$UE_PROJECT" -game -VaCuusAgent=route -ExecCmds="vacuus.Feature ops"
```

Configure your client for a stdio server. Substitute absolute paths to your project, CLI and DevUI directory. On Windows include `.exe`. The client starts the CLI as a child process.

```json
{
  "mcpServers": {
    "vacuus": {
      "command": "/project/Plugins/VaCuus/Intermediate/Preview/vacuus",
      "args": [
        "mcp", "--project", "/project/Game.uproject", "--session", "route",
        "--root", "/project/Plugins/VaCuus/Content/DevUI"
      ]
    }
  }
}
```

The example uses the plugin's demo files. For game documents, set `--root` to `/project/Content/DevUI`.

Omit `--project` and `--session` for Preview only. Omit `--root` for game access only. The CLI uses [MCP tools over stdio](https://modelcontextprotocol.io/specification/2025-11-25/server/tools). Screenshots arrive as PNG image blocks. Other results are JSON in text blocks.

| Tool | Arguments | Result |
| --- | --- | --- |
| `vacuus_preview` | `document`, optional `size`, `frame` and `scenario` | Warm capture under the specified asset root |
| `vacuus_views` | None | View IDs, dimensions and document counts |
| `vacuus_tree` | Optional `view` | Top visible document, parent indices, rectangles, focus, leaf text and classes. Up to 4,096 entries |
| `vacuus_styles` | `id` | Element state and declarations, including available file, line and selector information |
| `vacuus_materials` | None | [Material catalog](material-controls.md#export-for-an-agent) with registered keys, allowed parameters and Preview presets |
| `vacuus_models` | Optional `view` | Model fields as diagnostic strings from the UI thread's last applied data |
| `vacuus_click`, `vacuus_hover`, `vacuus_focus` | `id` | Pointer or focus action on a visible target |
| `vacuus_drag` | `from` and `to` | Mouse movement from the centre of one ID to the other |
| `vacuus_key`, `vacuus_text`, `vacuus_device` | `value` | Named key, text for the focused control or prompt device |
| `vacuus_screenshot` | None | Game viewport with UI |
| `vacuus_capture` | Optional `view` | [Model fixture](capture.md) for Preview |
| `vacuus_record_start`, `vacuus_record_stop` | Optional `view`, optional `state` on start | Initial fixture on start, [scenario and skipped count](capture.md) on stop |

Give each view operation a numeric `view` when multiple views are live. A pointer action requires the centre to hit the intended target or its descendant. Check focus, text or a new screenshot after an action. Animation and game callbacks may take additional frames.

**Try this task with an agent.** List views, read the tree, click `tab-pack`, click `split`, drag `pockets-a` to `pockets-b` and confirm four cells in each slot. Capture a screenshot. Then use the [inventory scenario](#replay-in-unreal) to turn the result into a regression check.

### Trust boundary

The game bridge is opt-in and compiled out of Shipping and Test builds. It uses local files in `Saved/VaCuus/Agent/<session>`. It opens no listener and exposes no arbitrary console command, script evaluation or path argument to the game. Stop the game to stop access. Use a separate session per game, with a private project folder. Any process able to write that directory can issue requests. The session name is not a credential. Use test accounts and synthetic data. Model strings, logs and screenshots may contain secrets. Review tool permissions and the data sent to your model provider. A live click has the same gameplay consequences as a player action.

## Replay in Unreal

```sh
Intermediate/Preview/vacuus verify-engine Content/DevUI/SummitOps/ops.rml \
  --editor "$UE_EDITOR" --project "$UE_PROJECT" --size 1600x900 \
  --scenario Web/apps/summit-ops/drag.json --tolerance 1 --out Saved/check-drag
```

Use a fresh output directory and a Development Editor with a rendering RHI. The controller applies the [same JSON steps](preview.md#replay-a-scenario) at 60 Hz. A fixed tick may contain several input events. It only advances after those actions, script microtasks and layout updates. `key: "back"` sends the interruptible `vacuusback` event. `{"drag":{"from":"pockets-a","to":"pockets-b"}}` uses real pointer motion. The input path starts at the RmlUi context. Testing hardware, Slate routing and OS focus still requires a running game.

Read `unreal.json` and `preview.json` for action traces and `comparison.json` for separate `engineIssues`, `previewIssues` and pixel differences. A missing target or failed assertion fails the check even with a permissive image threshold. Exact images are required by default. Review `diff.png` before choosing project-specific `--tolerance` and `--max-changed` settings. Text rasterization, shaders and antialiasing can differ across devices. The `focus.json` scenario navigates to the end of 10,000 rows. `virtual.json` tests both collections and `operations.json` tests the map, inventory and skills.

## Detect layout jitter and inspect cost

```sh
Intermediate/Preview/vacuus preview Content/DevUI/SummitOps/ops.rml \
  --frame 60 --motion --profile --debug --stable tab-map --max-shift 0.5 \
  --size 1600x900 --out Saved/profile.png
```

- `--motion` paints every tick and records the range of x, y, width and height in physical pixels for every visible ID. The sidecar includes the largest step and its tick. A transient jump counts even when the last frame matches the first.
- Repeat `--stable` for a score, its unit and the adjacent icon. Each must stay visible and within the allowed total excursion on each axis. Use `--motion-from 520` to skip an intentional entrance. For example, check `Northbound/showcase.rml` with `--frame 640 --motion-from 520 --stable elevation --stable elevation-unit`.
- `--profile` ranks IDs by DOM writes, repeated identical writes, geometry reads, box changes, maximum subtree nodes and text bytes. JS operations on anonymous nodes count toward their nearest named ancestor. A parent and its descendants overlap in subtree totals. Counters are diagnostic clues. They cannot establish GPU time or per-element allocator usage.
- `profile` includes final QuickJS heap bytes, maximum tree size and CPU milliseconds in the regular script tick, layout update and paint submission phases. Action-specific flushes, loading and PNG encoding are separate. Use Unreal Insights for runtime scheduling and GPU costs.
- `--debug` collects console messages, `console.trace` stacks, delivered listener events and emitted names with their ticks. It caps the trace at 512 entries. Use `--styles` for declaration provenance and `vacuus symbolicate --bundle <bundle.js> --stack <trace.txt>` with a source map to recover TSX locations. Console warnings and errors remain diagnostics.

## Check translations and right-to-left layouts

Use `--insets 20,48,20,16` to simulate a display cutout when testing a [SafeArea](advanced-game-ui.md#safe-zones-breakpoints-and-theme-tokens). The order is left, top, right, bottom in physical pixels.

Save one file per language. Use the same keys as the in-game translation table.

```json
{"lang":"ar","dir":"rtl","strings":{"Start":"ابدأ","Back":"رجوع"}}
```

```sh
Intermediate/Preview/vacuus preview Content/DevUI/Menu/main.rml \
  --locale locales/ar.json --font fonts/MenuArabic.ttf --out Saved/menu-ar.png
```

The renderer applies `lang` and `dir` on the document, resolves exact RML text keys and supports `vacuus.translate` substitutions. Translation enables layout checks. The report flags clipped text, viewport overflow, overlapping controls and characters absent from all opened TTF and OTF faces. Coverage is a codepoint check. Review the PNG for font selection, shaping, mixed-direction runs, mirrored icons and reading order.

Add `"locales":["en.json","ar.json"]` to a [batch manifest](preview.md#test-a-screen-matrix) to cross languages, sizes and input devices. The first file defines the required key set. Missing entries fail before rendering. Supply fonts relative to the screen's asset root. Each output filename includes the language tag. Use `--pseudo` separately to stress longer copy.
