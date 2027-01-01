<!--
  Images are linked by RELATIVE path and live in docs/marketing/ (sources and recipes:
  docs/marketing/README.md). This file also ships inside the plugin package
  (Config/FilterPlugin.ini, /README.md) and docs/marketing/ does not, so the packaged copy shows
  each image's alt text instead -- accepted: only docs/buyer/ ships (Tools/fab_inventory.sh).
  README images are compact WebP files in Git. Full videos live on vacuus.ufna.dev.
-->

<p align="center">
  <a href="https://vacuus.ufna.dev/">
    <picture>
      <source media="(prefers-color-scheme: dark)" srcset="docs/marketing/brand/vacuus-wordmark-dark.svg" />
      <img src="docs/marketing/brand/vacuus-wordmark-light.svg" alt="VaCuus" width="380" />
    </picture>
  </a>
</p>

<p align="center">
  <strong>Game UI in HTML/CSS for Unreal Engine — rendered off the game thread.</strong><br />
  RmlUi layout and styling, optional JavaScript, on a dedicated UI thread —<br />
  the game thread pays for a queue write and a snapshot read, nothing else.
</p>

<p align="center">
  <a href="docs/buyer/setup.md">Get started</a> &nbsp;|&nbsp;
  <a href="#niagara-in-the-ui">3D &amp; Niagara</a> &nbsp;|&nbsp;
  <a href="docs/buyer/native-materials.md">Unreal materials</a> &nbsp;|&nbsp;
  <a href="#features">Features</a> &nbsp;|&nbsp;
  <a href="#measured-not-promised">Performance</a> &nbsp;|&nbsp;
  <a href="https://vacuus.ufna.dev/">Website</a> &nbsp;|&nbsp;
  <a href="https://github.com/ufna/VaCuus/releases">Download</a> &nbsp;|&nbsp;
  <a href="https://fab.com/s/6571fd1716eb">Fab</a>
</p>

<p align="center">
  <a href="https://github.com/ufna/VaCuus/releases/latest"><img src="https://img.shields.io/github/v/release/ufna/VaCuus?style=flat-square&label=release&labelColor=12171f&color=ffb43c" alt="Latest release" /></a>
  <a href="docs/buyer/setup.md"><img src="https://img.shields.io/badge/Unreal%20Engine-5.6%2C%205.7%2C%205.8%2C%205.9-e7edf5?style=flat-square&logo=unrealengine&logoColor=white&labelColor=12171f" alt="Unreal Engine 5.6, 5.7, 5.8, 5.9" /></a>
  <a href="docs/buyer/setup.md"><img src="https://img.shields.io/badge/platforms-Win%2C%20Mac%2C%20Linux%2C%20Android%2C%20iOS%2C%20Web-6fd3f7?style=flat-square&labelColor=12171f" alt="Windows, macOS, Linux, Android, iOS, Web" /></a>
  <a href="LICENSE.md"><img src="https://img.shields.io/badge/license-MIT-9aa6b4?style=flat-square&labelColor=12171f" alt="MIT License" /></a>
</p>

<p align="center">
  <a href="site/public/shots/refhud.png"><img src="docs/marketing/readme/refhud.webp" alt="Northbound HUD with two live leaderboards, an event feed, gear cooldowns and a minimap against a mountain skyline" width="100%" /></a><br />
  <sub><code>vacuus.RefHud</code> — Northbound in Unreal Engine. Two teams of 24, 64 moving radar blips and 1,732 live nodes.</sub>
</p>

You author screens as `.rml`/`.rcss` documents — the web languages, not a UMG graph — and
the plugin runs them on its own UI thread: layout, styling and draw-command recording all
happen away from the game thread, which only enqueues input and reads back a snapshot.
Optional JavaScript (QuickJS) and a TypeScript/Preact workflow sit on top. Rendering goes
through the engine's RHI into a persistent render target that Slate composites, so a
document can be a full-screen HUD or a panel on a quad in the world.

> **Free for commercial use under [MIT](LICENSE.md).**
>
> **VaCuus 2.7.0 supports Unreal Engine 5.6, 5.7, 5.8 and 5.9.**
> [Download the source archive for your engine](https://github.com/ufna/VaCuus/releases/tag/v2.7.0)
> and [install it in a C++ project](docs/buyer/setup.md). UE 5.9 on Linux is the primary
> development and test environment. See [what changed in 2.7.0 and which builds were tested](https://github.com/ufna/VaCuus/releases/tag/v2.7.0).
> [Supported platforms](https://vacuus.ufna.dev/#platforms) include Windows, macOS, Linux,
> Android and iOS, with consoles on request. [WebGPU on UE 5.9](docs/buyer/setup.md#webgpu-on-ue-59)
> is included in the UE 5.9 archive. [Play Northbound Expedition](https://vacuus.ufna.dev/play/).
> Breaking API changes are reserved for major versions and documented in release notes.

## Niagara in the UI

Open a 3D chest above a scrolling reward bar. The same Niagara particles refract the lid, the icons and the game world behind them. The chest has its own lights, so it stays readable when night falls in the level.

[![Aurora Vault in Unreal Engine 5.9. A blue crystal rises from a chest as a Niagara wave bends the reward bar and the fjord. Download the full English video.](docs/marketing/readme/vault.webp)](https://vacuus.ufna.dev/northbound/aurora-vault.mp4)

[Download the English video (37 seconds, 1080p60)](https://vacuus.ufna.dev/northbound/aurora-vault.mp4) / [Connect your own Niagara effect in Blueprint or C++](docs/buyer/scene-integration.md#refract-the-background-with-your-own-niagara-effect)

In the [UE 5.9 release](https://github.com/ufna/VaCuus/releases/download/v2.7.0/VaCuus-2.7.0-UE5.9.zip), run `vacuus.Feature vault fjord` in UE 5.9 with Niagara enabled. Choose **Inspect FX** and toggle **Refraction** to compare the same particles. Run `vacuus.Feature vault live` to try it over your own level. [Setup and rendering costs](docs/buyer/scene-integration.md#open-a-reward-chest).

Active previews follow the game frame rate by default. Set **Max Frames Per Second** to cap a preview independently. If an existing preview relies on level lights or preplaced effects, turn off **Isolated Studio** before starting it.

## Blueprint arguments and UI debugging (2.5.1)

- [Build JavaScript arguments in Blueprint](docs/buyer/setup.md#call-a-javascript-function-from-blueprint) with **Make JS String**, **Number**, **Bool** and **Null**. Connect them to **Make Array** and pass the result to **Call Js**.
- [Create a TSX screen in your game](docs/buyer/project-tools.md#create-a-tsx-screen-in-your-game). The template now links the local Preact adapter and runs in Preview. [Trace a click or inspect RCSS](docs/buyer/development-and-debugging.md) while you edit.
- Use [one-byte alpha masks](docs/buyer/assets-and-tokens.md#load-a-one-color-image-as-a-mask) for tinted icons and [device depth](docs/buyer/scene-integration.md#tint-a-silhouette-from-device-depth) for shaded silhouettes.

## Native Unreal materials in CSS (2.5.0)

Drive a shield from health, animate a hologram or apply one spectral filter to a whole panel.
Register a **User Interface** material under a key and reference it in RCSS.

```css
#shield { decorator: shader(hud-shield); }
```

[![Material Lab in Unreal Engine 5.9 with a plasma core, power slider and six material samples](docs/marketing/readme/lab.webp)](https://vacuus.ufna.dev/#materials)

[Watch 30 seconds in Unreal](https://vacuus.ufna.dev/#materials) or run `vacuus.Feature lab` in a development game.
Use `vacuus.Feature prism` to compare the same material on UI pixels and on the 3D scene.

[Material Lab](docs/buyer/material-lab.md) includes six interactive materials. The UE 5.9 archive includes the graphs.
For UE 5.6–5.8, [generate the samples once](docs/buyer/material-lab.md#generate-the-samples) using the included editor script.
Use [group and backdrop filters](docs/buyer/native-materials.md), static brushes and [script controls](docs/buyer/material-controls.md) with your own UI materials on any supported version.
Agents can query `vacuus_materials` over MCP to discover keys, exposed parameters and defaults.
[Preview](docs/buyer/preview.md) approximates the samples with presets. Verify the final graph in Unreal.

## Fixed in VaCuus 2.4.1

Populate a bound model and load its document in the same game tick. The first evaluation
can now read the updated values, including newly added array elements. A failed load
keeps the previous screen's JavaScript subscriptions and preserves the order of model
changes in recorded scenarios. [How queued loads share model values](docs/buyer/gotchas.md#data-binding-and-js)

This patch also fixes standalone compilation of Basecamp and Expedition with unity builds
and precompiled headers disabled. Expedition now has a volume slider in Settings.

## New in VaCuus 2.4

Play [Northbound Expedition](https://vacuus.ufna.dev/play/) in a WebGPU browser on desktop or mobile.
Drag to turn the crew, pick a route and time your boosts on the cable car.
[Build it with UE 5.9](docs/buyer/setup.md#webgpu-on-ue-59) or try the same UI in [Preview](docs/buyer/preview.md).

Already shipping on an older version? The [MIT grant for earlier releases](COMMERCIAL.md)
covers all 16 GitHub releases through 2.3.0. You can stay on your current version.

## VaCuus 2.3

Run `vacuus.Feature expedition` in a development game. [Northbound Expedition](docs/buyer/expedition.md) is a nine-screen game with three animated scouts, a market, crafting, quests, save slots and a timed cable-car crossing. Try [native settings with rollback, group scene capture and video playback](docs/buyer/expedition-integration.md). Preview can replay the entire trip offline.

- [Import a Widget Blueprint or Figma frame](docs/buyer/import-ui.md) as RML and RCSS. Give your agent the source IDs and warnings to connect assets and game logic.
- [Verify staged UI dependencies](docs/buyer/assets-and-tokens.md#verify-a-cooked-or-staged-game) including files referenced by scripts.
- [Use Grid auto-placement, intrinsic tracks and animated CSS transforms](docs/buyer/layout.md). Test focus and motion with the matching version of Preview.

## VaCuus 2.2

[Turn a play session into a regression test](docs/buyer/agent-qa.md). Use `record start --state` to capture game data between actions. Run `expect` to generate and verify assertions, `explore` to find unreachable controls and `audit` to locate abrupt motion, layout changes and slow elements. The locale matrix checks long text, CJK and RTL layouts.

## VaCuus 2.1

Run `vacuus.Feature camp` in a development game to try [Expedition Basecamp](docs/buyer/basecamp.md).
Equip a scout, take a radio call and change course. [Watch the 22-second Preview tour at 60 fps](https://vacuus.ufna.dev/northbound/basecamp.mp4?v=60fps).
Use matching plugin and Preview versions. Download optional [GAS](https://github.com/ufna/VaCuus/releases/download/v2.7.0/VaCuus-2.7.0-GAS.zip) and [MVVM](https://github.com/ufna/VaCuus/releases/download/v2.7.0/VaCuus-2.7.0-MVVM.zip) integrations separately.

| Task | Start here |
| --- | --- |
| Give an agent a real screen to fix | [Generate TypeScript from Unreal](docs/buyer/project-tools.md), [record a scenario](docs/buyer/capture.md) and [audit its layout, motion and artwork](docs/buyer/visual-audit.md). |
| Build a playable menu | Combine [radial input, inventory and dialogue](docs/buyer/gameplay-systems.md) with [controller cues and loading screens](docs/buyer/feedback-loading.md). |
| Iterate in a running game | [Keep state on reload and profile a view](docs/buyer/runtime-iteration.md). [Pack sprites and generate theme tokens](docs/buyer/assets-and-tokens.md). |
| Connect a project | [Bind GAS or MVVM](docs/buyer/model-integrations.md) and [route local multiplayer, touch and VR input](docs/buyer/multiplayer-input.md). |

## Interactive examples and tools

| Try it | What to look for |
| --- | --- |
| [Connect an AI agent](docs/buyer/agent-tools.md) | Read the in-game UI tree, inspect styles and model fields, click controls and capture the game through MCP. |
| [Run the same scenario twice](docs/buyer/agent-tools.md#replay-in-unreal) | Use a warm renderer while iterating, then replay JSON in Unreal. Check motion, script events, cost and translated layouts. |
| [`vacuus.Feature ops`](docs/buyer/advanced-game-ui.md) | Plot a route, drag supplies between slots, browse 10,000 entries by gamepad and unlock skills. |
| [`vacuus.Feature vault`](docs/buyer/scene-integration.md#open-a-reward-chest) | Rotate a PBR chest in an isolated studio. Add `fjord` or `live` to see Niagara refract the chest, UI and world. |
| [`vacuus.Feature scene`](docs/buyer/scene-integration.md) | Rotate a 3D item. Anchor Niagara effects to the interface and limit work on distant world panels. |
| [Gear Relay](docs/buyer/advanced-game-ui.md#gear-relay) | Animate a button without moving its hit area. Run `vacuus.Feature relay world` to separate three layers and fire Niagara from the selected button. |
| [CSS and rendering](docs/buyer/rendering-2.md) | Try percentage radii, antialiased rings at one sample and standard stylesheet links. |
| [Accessibility](docs/buyer/accessibility.md#check-actual-unreal-screenreader-announcements) | Verify the words that Unreal ScreenReader sends to the speech synthesizer. |


Run `vacuus.Feature trail` to try the [Trail Console](docs/buyer/game-components.md#trail-console) in Unreal.
The [game library](docs/buyer/game-components.md) offers 55 Preact components,
including live gauges, dialogue choices, subtitles and player preferences.
Connect [Enhanced Input profiles](docs/buyer/game-input.md) and
[world markers](docs/buyer/markers.md) to a screen. Enhanced Input must be enabled.
[Grid and calc()](docs/buyer/layout.md) support named areas, automatic tracks and nested arithmetic.

Get the [matching Preview tools](docs/buyer/preview.md#choose-a-desktop-build) for your platform.
[Debug styles and JavaScript](docs/buyer/development-and-debugging.md) with a live example in Preview and Unreal.
An agent can [replay inputs](docs/buyer/preview.md#replay-a-scenario), inspect styles,
find clipping or low contrast and [compare a capture with Unreal](docs/buyer/preview.md#compare-with-unreal).

```sh
Intermediate/Preview/vacuus batch Tools/Preview/screens.json --columns 4 --out Saved/Preview/check
```

The [screen matrix](docs/buyer/preview.md#test-a-screen-matrix) produces 16 cases, a contact sheet
and machine-readable results.

## Desktop tools and samples

**Try the [Radio Log](docs/buyer/game-components.md#dialogue-and-input-prompts).**
Run `vacuus.Feature radio` in a development build. Switch from keyboard to gamepad
mid-sentence and the Skip prompt follows. `Typewriter` reveals text without splitting
emoji or accented characters. Players can skip the animation or turn on instant text.
The accessibility snapshot includes the full line from the start.

**Give your agent a [desktop preview](docs/buyer/preview.md).**
Download the CLI for [Windows x64](https://github.com/ufna/VaCuus/releases/download/v2.7.0/VaCuus-2.7.0-Preview-Windows-x64.zip) or [Apple Silicon](https://github.com/ufna/VaCuus/releases/download/v2.7.0/VaCuus-2.7.0-Preview-macOS-arm64.zip),
or [build on Linux](docs/buyer/preview.md#build-once-on-linux). Run the same screen with
`--input-device keyboard`, `gamepad` or `touch` and check the PNG and JSON report
without launching Unreal. [Record motion](docs/buyer/preview.md#record-motion)
or compare against a baseline in CI.

**Keep your [CommonUI stack](docs/buyer/common-ui.md).**
The optional [CommonUI companion](https://github.com/ufna/VaCuus/releases/download/v2.7.0/VaCuus-2.7.0-CommonUI.zip) lets a VaCuus screen share the stack
with native widgets. Open a confirmation dialog, press Back and return to the same
document. Install the companion alongside VaCuus in a C++ project.

**Play [Northbound](docs/buyer/game-components.md#northbound).** Run `vacuus.Northbound`
to choose gear and time three boosts on the climb. The altitude readout now keeps
its digits and unit aligned as the score rises. Use `vacuus.Northbound auto` to loop
the expedition.

## Features

Start with the [Preact game components](docs/buyer/game-components.md).
Arrange controls with [Grid and `calc()`](docs/buyer/layout.md), add
[layer effects](docs/buyer/layers.md) and [shape multilingual text](docs/buyer/typography.md).
See how [world panels stay readable as exposure changes](docs/buyer/world-tonemap.md)
and how [accessibility snapshots](docs/buyer/accessibility.md) expose controls to Slate.

Use `layout-boundary: on` on an absolute or fixed overlay so
changes inside it can update just that subtree. Opt-in Unreal Insights scopes
show the cost of RmlUi styling and layout.
[Layout boundaries](docs/buyer/perf-guide.md#layout-boundaries).

SVG files, inline SVG, SVG decorators and Lottie animations are built in. See
[vector assets](docs/buyer/vector-assets.md) for markup, resource paths and cost,
or run `vacuus.VectorDemo` in the editor.

<table>
  <tr>
    <td width="42%" valign="middle">
      <h3>Vector art and animation</h3>
      <p>Use SVG files, inline SVG or SVG decorators for icons and artwork. Play Lottie animations from JSON, with resources loaded from the same cooked bundles as the rest of your interface.</p>
      <p><a href="docs/buyer/vector-assets.md">SVG and Lottie guide</a></p>
    </td>
    <td width="58%">
      <a href="site/public/shots/vectors.png"><img src="docs/marketing/readme/vectors.webp" alt="Skybreaker achievement with a winged badge, four SVG and Lottie examples and a mountain backdrop" width="640" /></a>
    </td>
  </tr>
  <tr>
    <td width="42%" valign="middle">
      <h3>The web's languages, a game's input</h3>
      <p>Screens are plain <code>.rml</code> and <code>.rcss</code> files on disk. <code>:hover</code>, <code>:active</code> and <code>:focus</code>, Tab navigation, text input with IME, wheel-scrolled lists — and clicks that pass through the UI to the game where you say so. Save the file and the editor live-reloads the document, no recompile.</p>
      <p>Bind <code>UPROPERTY</code> data straight into the markup, script it in JavaScript, or author in TSX with Preact via <code>vacuus dev</code>.</p>
    </td>
    <td width="58%">
      <a href="site/public/shots/m2demo.png"><img src="docs/marketing/readme/m2demo.webp" alt="Field Kit showing squad buttons, a callsign field, scrolling gear and a pass-through inspection panel" width="640" /></a>
    </td>
  </tr>
  <tr>
    <td valign="middle">
      <h3>On the screen, or in the world</h3>
      <p><code>UVaCuusWidget</code> puts a document in UMG; <code>UVaCuusWorldComponent</code> puts the same document on a quad in the level. World panels take clicks by raycast, and data binding and JavaScript keep running on them exactly as on screen.</p>
    </td>
    <td>
      <a href="site/public/shots/world.png"><img src="docs/marketing/readme/world.webp" alt="An angled world panel with a live activity feed and health bars above a snowy valley" width="640" /></a>
    </td>
  </tr>
  <tr>
    <td valign="middle">
      <h3>Glass over the live scene</h3>
      <p><code>backdrop-filter: blur(…)</code> blurs the actual 3D scene behind a panel, rounded or square, and re-blurs it every engine frame at composite time — the document itself can stay idle and publish nothing while the world behind it moves.</p>
    </td>
    <td>
      <a href="site/public/shots/glass.png"><img src="docs/marketing/readme/glass.webp" alt="Optics Lab comparing rounded and square blur with a clear view of the mountain station" width="640" /></a>
    </td>
  </tr>
  <tr>
    <td valign="middle">
      <h3>Scalable frames from Unreal materials</h3>
      <p><code>material-box(…)</code> draws your UI material with nine-slice corners that keep their size as a panel grows. Repeat the border around an open centre, fade it with the element, or use a continuous material gradient across the whole frame.</p>
      <p><a href="docs/buyer/ui-recipes.md">Material, focus and layout recipes</a>. Linear, radial and conic gradients and <code>shader(…)</code> backgrounds remain available too.</p>
    </td>
    <td>
      <a href="site/public/shots/material-box.png"><img src="docs/marketing/readme/material-box.webp" alt="The same Unreal UI material stretched with shader and nine-sliced with material-box, on wide, tall and small panels" width="640" /></a>
    </td>
  </tr>
</table>

### Off the game thread, by construction

One process-wide UI thread owns every RmlUi context — RmlUi's state is process-global, so
this is the shape it has to have. Each UI frame drains the command queue, updates layout and
style, publishes a snapshot of the interactive regions, and records draw commands without
touching the GPU. The render thread replays them into a persistent render target that Slate
composites. Slate needs a synchronous *Handled / Unhandled* answer about geometry that lives on
another thread; the snapshot is that answer.

<p align="center">
  <img src="docs/marketing/readme/threads.svg" alt="One UI frame across three threads: the game thread enqueues input and reads a snapshot; the UI thread drains, updates, publishes the snapshot and records commands; the render thread replays them into a render target that Slate composites. An unchanged frame crosses nothing." width="100%" />
</p>

### Measured, not promised

These figures come from the original 1,732-node reference HUD in August 2026.
Northbound uses the same model with different artwork and draw calls.
The original run used cooked Shipping, Linux, Vulkan, 1920×1080 and UE 5.8.1.

| | Measured | Budget | Headroom |
| --- | ---: | ---: | ---: |
| Game thread, per frame | **0.008–0.009 ms** | 0.10 ms | ~8–11× |
| Composite only, idle UI | **0.002 ms** | 0.05 ms | ~12–25× |
| Added RAM, JS heap included | **+14.3 MB** | 32 MB | ~2.2× |
| Added disk, binary + cooked bundle | **+3.22 MiB** | 10 MB | ~3× |

A static HUD published **1 frame in 6,910** — publication is withheld while the content hash
is unchanged, so a static pause menu costs only its composite. Use
`vacuus.RefHud baseline` with `vacuus.M1HUD.PerfLog 1` to profile the original layout.
See the [performance guide](docs/buyer/perf-guide.md) for the method and build settings.

A separate [comparison project](https://github.com/ufna/VaCuus/tree/master/Tools/Benchmark)
measures game-thread CPU in a common scene and validates the rendered frames.
Its measurements include the entire host frame. The figures above use a different scope.

The reference-HUD baseline above was measured before vector support. See
[vector assets](docs/buyer/vector-assets.md) for SVG/Lottie costs and their measurement.

## Read these, in this order

| Page | What it answers |
| --- | --- |
| [`docs/buyer/setup.md`](docs/buyer/setup.md) | **Start here.** What is in the package, what your project needs, first document, and how UI ships in a cooked build. |
| [`docs/buyer/gotchas.md`](docs/buyer/gotchas.md) | Every recorded surprise, numbered. Read before your first authoring day — most of them cost someone a debugging session already. |
| [`docs/buyer/rcss-matrix.md`](docs/buyer/rcss-matrix.md) | The exact supported RCSS surface, generated from the vendored RmlUi this plugin ships. RCSS is not CSS; this page is the difference. |
| [`docs/buyer/vector-assets.md`](docs/buyer/vector-assets.md) | SVG files, inline SVG, SVG decorators and Lottie animation, with resource paths and cost. |
| [`docs/buyer/native-materials.md`](docs/buyer/native-materials.md) | Draw UI materials, expose named controls to agents and filter panels or live backdrops. |
| [`docs/buyer/ui-recipes.md`](docs/buyer/ui-recipes.md) | Scalable Unreal material frames, script focus, measured label sizes and independent touch gestures. |
| [`docs/buyer/perf-guide.md`](docs/buyer/perf-guide.md) | The budgets, the measured numbers, and the idioms that keep a HUD inside them. |
| [`docs/buyer/ai-guide.md`](docs/buyer/ai-guide.md) | **If an AI agent writes your UI.** How to edit the interface, render it, and verify each state from source. `AGENTS.md` beside this file is the short version an agent finds on its own. |

**Using Claude Code, Codex, Cursor or Copilot?** One line in your project's own
`CLAUDE.md` / `AGENTS.md` is enough to point it at the right pages:

```markdown
UI is VaCuus (HTML/CSS off the game thread). Before touching anything under
Content/DevUI, read Plugins/VaCuus/docs/buyer/ai-guide.md and
Plugins/VaCuus/docs/buyer/rcss-matrix.md.
```

## Install, in one paragraph

**From [Fab](https://fab.com/s/6571fd1716eb)**: the launcher installs the plugin **into
the engine, not into your project** — Epic builds the binaries for code plugins, so
nothing compiles on your machine and a **Blueprint-only project works**. Enabling it is
the whole install. **From source** (a [release archive](https://github.com/ufna/VaCuus/releases)
or this repository): your project must be a C++ project —
a Blueprint-only project has no toolchain to compile it with (converting takes two
minutes: Tools → New C++ Class → None). Drop the folder into
`<YourProject>/Plugins/VaCuus`, so that `VaCuus.uplugin` lands at
`<YourProject>/Plugins/VaCuus/VaCuus.uplugin`, and the first editor launch compiles the
modules once. Either way, enable it in `Edit → Plugins` or in your `.uproject`:

```json
"Plugins": [
    {
        "Name": "VaCuus",
        "Enabled": true
    }
]
```

The package root *is* the plugin folder — there is no extra directory level to strip.
`setup.md` §0 has the full version of this, including the two ways a shipped copy differs
from the repository.

**Verify it works**: the console knows `vacuus.M2Demo` — run it and an interactive demo
document appears. `Automation RunTests VaCuus` runs the suite; the test source and its
fixtures ship on purpose.

**A symlink instead of a copy works at runtime but breaks the build**: Unreal Build
Accelerator's file detours see the symlinked path and the real path as two different files
and abort renaming an object file (`cross-process rename-while-open`). To keep the plugin
outside the project, use `AdditionalPluginDirectories` in your `.uproject` instead — and
point it at a **parent** of the plugin directory, never at the plugin directory itself.

## What is in the package

```
VaCuus.uplugin              Plugin descriptor
Content/DevUI/              The RML/RCSS documents the plugin ships, demos and test fixtures
Resources/Icon128.png       Icon shown in the editor plugin browser
Shaders/                    The UI shaders, including the scene-colour backdrop path
Source/ThirdParty/RmlUi/    Vendored RmlUi 6.x — bit-exact upstream plus recorded patches
Source/ThirdParty/quickjs-ng/  Vendored QuickJS-ng, the JavaScript runtime
Source/VaCuusRml/           The vendored library, built as a module (Runtime, Default)
Source/VaCuus/              Runtime core: the UI thread, VFS, subsystem, views (Runtime, Default)
Source/VaCuusRender/        Record -> RHI replay -> Slate composite, UMG widget (Runtime, PostConfigInit)
Source/VaCuusJs/            The JavaScript host and the DOM facade (Runtime, Default)
Source/VaCuusEditor/        Live reload and the bundle factory (Editor, PostEngineInit)
Web/                        Optional TypeScript/Preact workflow, source-only (npm-install it yourself)
docs/buyer/                 Setup, authoring guides, API recipes and localization
```

There is no `Binaries/` directory in the package and that is Fab's rule for sellers of
UE-facing code: what we upload is source. The binaries a Fab install carries are Epic's
build of that source, and they land in the engine — a source install compiles them on
your machine instead.

Every RmlUi call happens on the UI thread; the game thread only enqueues commands and reads
a published interactive-region snapshot. Runtime code logs under the `LogVaCuus` category
declared in `Source/VaCuus/Public/VaCuusDefines.h` — that is the category to raise to
`Verbose` when something is quiet.

## Third-party components

The runtime libraries are vendored in-tree with their licenses beside them:

- **RmlUi 6.x** — `Source/ThirdParty/RmlUi/LICENSE.txt`. The document, layout and styling
  engine. Patches applied to it are recorded rather than silent; see `VENDORED_TAG.txt`.
- **QuickJS-ng** — `Source/ThirdParty/quickjs-ng/LICENSE`. The JavaScript runtime, with its
  symbols deliberately kept out of the module's export table.
- **LunaSVG / PlutoVG** — SVG rendering; **rlottie** — Lottie animation. Their licenses
  and the FreeType, libpng and zlib notices are collected in
  [`THIRD-PARTY-NOTICES.md`](THIRD-PARTY-NOTICES.md).

VaCuus is [MIT licensed](LICENSE.md), including the plugin, Preview, web tools,
sample code and optional integrations. You can ship commercial games without
paying a VaCuus fee. Include the MIT notice and applicable third-party notices
when you distribute the software. Unreal Engine and Fab have their own terms.
See [earlier versions and existing licenses](https://github.com/ufna/VaCuus/blob/master/COMMERCIAL.md).

## Support

[Report a bug or ask a question](https://github.com/ufna/VaCuus/issues) in public.
For a private UI review, help integrating a screen or sponsored development,
[work directly with the author](https://vacuus.ufna.dev/support).

---

*Working on the plugin itself rather than with it?* The host-project layout, the
two-working-trees hazard and the arrangements that do and do not remove the duplication are
in [`docs/dev/host-project.md`](docs/dev/host-project.md), which is repo-only.
