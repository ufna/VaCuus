# Automated UI preview

VaCuus Preview renders a document on Windows x64, macOS on Apple Silicon or Linux without launching Unreal. Each capture gives your agent a PNG and a JSON report.

For a first debugging session, [watch a text field, trace a click and inspect its styles](development-and-debugging.md).

You can [capture model data and record actions](capture.md) or [audit a screen with evidence for each finding](visual-audit.md). Use a matching CLI and plugin when running these commands.

For the persistent renderer, MCP, layout jitter, profiling and translation checks see [agent tools](agent-tools.md).

For Windows and macOS, extract the portable tool below into `Intermediate/Preview` under the **VaCuus 2.5.0** plugin root. The [engine ZIP](setup.md) includes the fonts, demo documents and prebuilt JavaScript in `Content/DevUI`. The Preview executables ship separately.

For the newest tools and samples, clone master with Git LFS enabled. To reproduce the [2.5.0 release](https://github.com/ufna/VaCuus/tree/v2.5.0), replace `master` with `v2.5.0`. Engine ZIPs omit the standalone build tools and OpenGL backend.

```sh
git clone --branch master --depth 1 https://github.com/ufna/VaCuus.git
cd VaCuus
git lfs pull
```

Edit the RML, RCSS or TSX source, rebuild a changed TSX bundle, then capture each required state. Read the report and compare the PNG. Apply any corrections to the source and repeat. Keep screenshots outside the document root.

## Choose a desktop build

| Host | How to get started |
| --- | --- |
| [Windows x64](preview-windows.md) | [Download the Windows ZIP](https://github.com/ufna/VaCuus/releases/download/v2.5.0/VaCuus-2.5.0-Preview-Windows-x64.zip) or build with MSYS2 UCRT64. Run `vacuus.exe` from PowerShell. |
| [macOS on Apple Silicon](preview-macos.md) | [Download the arm64 ZIP](https://github.com/ufna/VaCuus/releases/download/v2.5.0/VaCuus-2.5.0-Preview-macOS-arm64.zip) or build with Xcode tools. Use a logged-in desktop session. |
| [Linux](#build-once-on-linux) | Build from source. Use SDL offscreen and a hardware or Mesa driver. |

Keep both executables and their libraries in `Intermediate/Preview`. To use them elsewhere, set `VACUUS_DEVUI` to an absolute path to the checkout's `Content/DevUI`. It supplies shared assets such as the default font. Save a separate image baseline for each OS, driver and font set.

## Build once on Linux

Use a C++20 compiler, CMake 3.20+, Ninja, Rust 1.88+ with Cargo, Git LFS and pkg-config. Install development packages for SDL2, SDL2_image, FreeType, libpng, zlib and json-c. Install HarfBuzz and ICU to exercise shaped text. The SDL offscreen driver needs OpenGL 3.3, which can run on Mesa software rendering in CI. The checkout needs the LFS font files. Commands below run from the plugin root.

```sh
cmake -S Tools/Preview -B Intermediate/Preview -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build Intermediate/Preview --parallel 8
ctest --test-dir Intermediate/Preview --output-on-failure
```

CMake builds the Rust command and the adjacent C++ renderer. Keep them together and rebuild after moving the checkout or changing the renderer. The executable also works through `node Web/packages/cli/bin/vacuus.mjs preview`. The sample includes a built bundle, so running it needs no npm install.

## Capture and test a state

```sh
V=Intermediate/Preview/vacuus
doc=Content/DevUI/FieldKit/kit.rml
"$V" preview "$doc" --strict --a11y --expect gear-compass --expect pack --out Saved/Preview/kit.png
"$V" preview "$doc" --click gear-cell --focus pack --expect detail --out Saved/Preview/cell.png
printf '%s\n' '{"kit":{"Selected":"cell"}}' > Saved/Preview/model.json
"$V" preview "$doc" --data Saved/Preview/model.json --focus pack --baseline Saved/Preview/cell.png --out Saved/Preview/from-data.png
```

Use a separate output per state. The last command requires the model and the click to produce the same image. Both captures focus the same button. On virtual macOS GPUs, two routes to the same state can differ by one level of RGB rounding. Check the element reports first. Use `--tolerance 1` only when that difference is acceptable for this scene. The default comparison remains exact. A baseline must be an RGBA8 PNG with matching dimensions. Pin fonts, GPU driver, DPI, renderer and capture frame for reproducibility. `--tolerance 2 --max-changed 12` allows up to 12 pixels with a difference greater than 2 in any channel, including alpha.

- `--root` sets the asset root. The default is the closest `DevUI` directory or the document's parent. Files resolve inside this root, then the checkout's `Content/DevUI`. Use unique names for project files. The engine resolves plugin content first.
- `--data` takes a UTF-8 JSON object keyed by model name. Each model is an object. Nested fields and arrays work in RML bindings. `vacuus.model('kit').get('Selected')` also reads the fixture.
- `--size 1920x1080 --dpi 1.5 --frame 12` captures at 200 ms. The default is 1280×720, DPI 1 and frame 2. Simulation starts at tick zero with a fixed 60 Hz clock. `--font` adds a root-relative font.
- `--click ID` dispatches a programmatic click after the initial update. `--focus ID` requests focus before capture. Check hit testing, game input and controller navigation in the engine.
- `--input-device keyboard|gamepad|touch` selects the initial prompt family. The default is `keyboard`, including mouse controls. Try the [radio demo](game-components.md#check-the-radio-demo) with each value. Scenarios can change the active device during a capture.
- `--expect ID` requires a visible, nonempty box. Repeat it for each required ID. Inspect coordinates to check clipping and overlap. `--a11y` checks control names, tab reachability and image descriptions. Always use unique IDs.
- `--watch` observes the document, model, baseline and loaded dependencies. It keeps the renderer warm, emits one JSON line per capture and stays alive after errors. Run the existing `vacuus dev` bundler alongside it for TSX changes.

## Replay a scenario

Use Preview 2.5.0 with the matching plugin. If building from source, use the same Git revision for both.

```sh
Intermediate/Preview/vacuus preview Content/DevUI/TrailConsole/trail.rml \
  --size 1600x900 --scenario Web/apps/trail-console/scenario.json \
  --strict --a11y --styles --out Saved/Preview/trail.png
```

The example changes device, climbs the route, shares supplies, answers a radio call and changes player preferences. A smaller scenario can test just one interaction. Save this JSON array and pass its path to `--scenario`.

```json
[
  { "wait": 3 },
  { "device": "gamepad" },
  { "wait": 2 },
  { "expect": { "id": "climb-prompt", "class": "vc-device-gamepad" } },
  { "click": "pages-crew" },
  { "wait": 2 },
  { "click": "share-tea" },
  { "wait": 2 },
  { "expect": { "id": "share-tea", "disabled": true } }
]
```

Each step takes one operation. Steps run in order at the same tick until `wait` advances the 60 Hz clock. The final image uses the later of `--frame` and the last wait. The report's `steps` array records actions with the original zero-based step number and tick. A failed assertion includes the expected state and the actual values. Keep scenarios within 512 steps, 3,600 ticks and 1 MiB. Put clicks and focus requests in the scenario when using it.

| Operation | Argument and effect |
| --- | --- |
| `hover`, `click` | Move to the center of the transformed box. A covered target fails the hit test. A click also sends mouse down and up. |
| `drag` | Give `from` and `to` element IDs. The pointer travels between their hit-tested centres. |
| `activate`, `focus` | Activate a control programmatically or request keyboard focus by ID. |
| `text` | Insert a string through the focused control's text input path. |
| `key` | Press and release `tab`, `shift+tab`, `enter`, `escape`, `back`, `space`, `backspace`, `delete`, `home`, `end`, `pageup`, `pagedown`, `left`, `right`, `up` or `down`. |
| `device` | Change to `keyboard`, `gamepad` or `touch` and notify subscribed scripts. |
| `expect` | Give an `id` and optionally `text`, `contains`, `value`, `class`, `visible`, `focused` or `disabled`. Visibility defaults to true. A sole `visible: false` also matches a missing element. |

## Inspect a layout

Add `--styles` to trace a property's winning declaration back to its selector, source and line in `elements[].styles`. Inline and generated values may lack a file position. Use `--layout` to flag viewport overflow, hidden content and overlap between focusable siblings. Intentional overlap can opt out with `data-layout-ignore` on a subtree. Scroll containers allow content to extend along their scroll axis. Repeat `--inside label,card` and `--no-overlap score,unit` to enforce specific relationships independently. These checks use projected rectangles. Inspect a screenshot for rotated or irregular shapes.

| Option | What to check |
| --- | --- |
| `--pseudo` | Expands resolved text by about one third and adds brackets before the final layout. It skips inputs, textareas and `data-noloc` subtrees. Pair it with `--layout`. |
| `--contrast 4.5` | Flags text below the chosen ratio on known solid backgrounds. Inspect `contrast.unknown` separately for text over images, effects or uncertain opacity. |
| `--simulate gray` | Transforms the PNG before baseline comparison. Use `protan`, `deutan` or `tritan` for a full-severity [Machado simulation](https://www.inf.ufrgs.br/~oliveira/pubs_files/CVD_Simulation/CVD_Simulation.html) in linear RGB. |
| `--flash-check` | Samples every tick through `--frame`. The heuristic flags more than six alternating brightness steps within 60 ticks, each changing at least one quarter of the frame by 48 or more levels out of 255. Inspect `flashTransitions` and `flashPeakTick`. |

These diagnostics help find regressions. They cannot certify accessibility or flash safety. Run pseudo-localization separately from video and flash detection. Color simulation produces still images only.

## Test a screen matrix

```sh
V=Intermediate/Preview/vacuus
"$V" batch Tools/Preview/screens.json --columns 4 --jobs 2 --out Saved/Preview/before
"$V" batch Tools/Preview/screens.json --columns 4 --baseline Saved/Preview/before --out Saved/Preview/after
```

Paths inside the manifest are relative to that file. Specify `sizes`, optional `devices`, optional [locale files](agent-tools.md#check-translations-and-right-to-left-layouts) in `locales` and a `screens` array. Give each screen a unique `name` and a `document`. Optional fields are `root`, `data`, `scenario`, `frame`, `dpi`, `expect` (an ID array), `strict`, `styles`, `a11y`, `layout`, `contrast`, `pseudo`, `font`, `profile`, `stable` (an ID array), `maxShift` and `simulate`. The sample covers two resolutions and two initial devices for four screens. A scenario can switch devices during a run. Keep the matrix to 128 captures or fewer with one to four parallel workers.

Use an empty output directory. Inspect `sheet.png` in manifest order and read `batch.json` for every result, including failures. Each case has a stable name derived from screen, dimensions and initial device. Baselines use those names. The same `--tolerance` and `--max-changed` settings apply to each case.

## Preview native materials

Use VaCuus and Preview 2.5.0 or later. Try the [native materials](native-materials.md) samples with the same Preview build.

```sh
V=Intermediate/Preview/vacuus
"$V" preview Content/DevUI/MaterialLab/lab.rml --size 1600x900 --frame 45 \
  --click prism --strict --out Saved/Preview/prism.png
"$V" preview Content/DevUI/Features/materials.rml --size 1920x1080 --strict \
  --out Saved/Preview/panels.png
```

Preview uses the same nine-slice geometry as Unreal for `material-box(key, size, margins[, border])`. OpenGL draws local stand-ins for the material and for `shader(key)`. The `filter: material(key)` and `backdrop-filter: material(key)` paths apply the `prism` preset as a moving spectral tint over the input layer. Other presets use a hue shift or a blur. Check the final pixels, scene sampling, blending and GPU cost in Unreal.

For your own documents, put a version 1 `materials.json` in the Preview root (up to 4 MiB). The root defaults to the nearest `DevUI` directory or the document's parent. Each root has its own catalog. A project never inherits the plugin's demo registrations. With a [live development session](agent-qa.md), export its registrations into a **new** file from the project directory.

```sh
vacuus materials --project Demo.uproject --session qa --out Content/DevUI/materials.json
```

You can also author a catalog before connecting to the game. This example gives `decorator: shader(charge)` a liquid fill and one scriptable parameter.

```json
{
  "version": 1,
  "materials": {
    "charge": {
      "static": false,
      "parameters": { "Power": { "type": "scalar", "default": 0.72 } },
      "preview": { "effect": "liquid", "color": "#2bffa4" }
    }
  }
}
```

- `preview.effect` selects a built-in preset. Choices are `gradient` (default), `box`, `glass`, `plasma`, `holo`, `frost`, `shield`, `loot`, `liquid` and `prism`. Only these built-in programs run. `preview.color` accepts `#RRGGBB` or `#RRGGBBAA`. A declared linear `Tint` vector takes precedence.
- `vacuus.materials()` returns a copy of the catalog. `vacuus.setMaterialScalar(key, name, value)` and `vacuus.setMaterialVector(key, name, r, g, b, a)` return a boolean. They require a mutable entry, a matching declared parameter and finite numeric values. Presets can use `Power` and `Tint`. Other parameters remain visible in the report. Values reset with each capture.
- Read `materialPreview.materials` for the effect, final parameters and any `filter: true` markers. `materialPreview.requiresUnreal` flags a capture that needs in-engine review. An unknown key emits a diagnostic and fails `--strict`. Its decorator shows pink stripes. An unresolved filter leaves its layer unchanged.

## Compare with Unreal

Install the plugin in `Plugins/VaCuus` in a C++ host project. Build its Development Editor target with automation tests and close any running editor. Set `UE_PROJECT` to the absolute path of the host's `.uproject` and `UE_EDITOR` to the matching `UnrealEditor-Cmd` executable. Run from that plugin checkout.

```sh
Intermediate/Preview/vacuus verify-engine Content/DevUI/Tests/preview_parity.rml \
  --editor "$UE_EDITOR" --project "$UE_PROJECT" --size 320x180 \
  --tolerance 1 --out Saved/Preview/grid-check
```

The command runs `VaCuus.Render.PreviewParity` in a fresh offscreen editor with a rendering RHI. It compares a GPU readback of the view against Preview, before Slate composition. Both clocks start at zero. `--pulses 45` captures tick 44 at 60 Hz. The default is eight pulses and the maximum is 120. The document must resolve to the same installed file in both hosts. Use a self-contained document with deterministic data. Add [a scenario](agent-tools.md#replay-in-unreal) to exercise scripted input in both renderers. The last wait can extend the capture to tick 3,600. Live gameplay requires a running game.

Open `unreal.png`, `preview.png` and `diff.png` together. Pink marks pixels above the channel tolerance. Read `comparison.json` for the count and `editor.log` for engine diagnostics. By default the comparison is exact. The rounded grid above allows one level out of 255 per channel because OpenGL and Vulkan can round the same antialiased edge differently. It still fails on any pixel outside that range. Keep exact checks on flat fills. Font rasterization, edge sampling, GPU drivers and rendering backends can all affect a full scene. Review differences before setting a per-scene budget.

## Record motion

Install FFmpeg with libx264 on PATH. Pass `--video` to write a silent H.264 MP4 beside the final PNG and JSON report. Use even dimensions. This example includes one trip and the return to gear selection.

```sh
Intermediate/Preview/vacuus preview Content/DevUI/Northbound/showcase.rml \
  --video --size 1600x900 --frame 1056 --strict --a11y --expect equip \
  --out Saved/Preview/Northbound/Northbound.png
```

By default the renderer streams tick zero and every second simulation tick to FFmpeg at 30 fps. This gives 529 video frames for the example above. Use `--video --video-fps 60` to capture every tick, including tick zero. The PNG always captures the requested tick. Transparent areas in the video composite over black. Video and watch mode are mutually exclusive. Read the `video` field on a successful record. Rendering and encoding time do not measure in-game frame rate.

## Machine contract

Parse stdout as JSON Lines. Accept a capture only when `ok` is true. Read `report` for the full JSON with a flat `elements` array. Each entry gives the parent index, tag, optional id, classes, text, projected border box in view pixels, visibility and focus state. A failed render may leave a previous image on disk. Check the current record before reading a file. Exit 0 means pass, 1 means a failed capture, assertion, audit or comparison, and 2 means invalid arguments or an operational error. Argument parsing errors print usage on stderr. `--strict` also fails on warnings.

## Scope of a capture

The tool compiles the plugin's RmlUi layout, vector adapter and QuickJS sources. A small preview DOM adapter supports bundled scripts, timers and read-only model fixtures. Bundle module imports first. The clock drives timers and animation frames. Game callbacks, live game state, localization tables and native IME are unavailable. Use trusted UI sources only.

For a [JS event](setup.md#send-text-between-javascript-and-blueprints), `--debug` records the event name without its payload. Preview's `vacuus.emit` can return `undefined`. Check the payload and game response at `OnJsEvent` in Unreal.

Offscreen GL renders into a transparent surface. Unreal materials, scene sampling, world depth, engine font atlases and final Slate composition require engine validation. MSDF text uses the available preview font path. A clean capture alone cannot certify pixel equivalence to the engine. Check [runtime accessibility](accessibility.md), [layer effects](layers.md), [typography](typography.md) and [world panels](world-tonemap.md) in the target build.
