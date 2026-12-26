---
title: Built for AI agents
description: Build a game interface from source, preview it with JSON fixtures and check the rendered state from an agent or CI.
prev: false
next: false
---

# Built for AI agents

An agent can build a screen, exercise its controls and show you the result in a pull request.
VaCuus keeps markup, styles and interaction code in source files. The [desktop preview](/docs/preview)
renders them on Windows, macOS and Linux without opening the editor. Test
[device prompts](/docs/game-components#check-the-radio-demo) with `--input-device`
to capture the same action for keyboard, gamepad and touch.

Give your agent the [task guide](/docs/ai-guide#implementation-and-verification) or start with [a text field that sends a message to Blueprint and displays the reply](/docs/setup#send-text-between-javascript-and-blueprints).

[Replay three design briefs](/#agent) to see the source, preview command and report for each screen.

## Northbound Expedition

Try this task with [Expedition](/docs/expedition). Buy a power cell, craft a beacon, claim the reward and make sure a second claim cannot grant more shards. Use [Agent QA](/docs/agent-qa) to generate checks for the balance and the disabled button. Replay the test at a second viewport size.

For an existing interface, start from a [Widget Blueprint or Figma export](/docs/import-ui). Use the generated node IDs to connect actions, then [verify assets in the staged game](/docs/assets-and-tokens#verify-a-cooked-or-staged-game).

## Expedition Basecamp

**VaCuus 2.1** Give an agent this test. Equip Afterglow, answer the radio and collect the supply drop twice. The shard count should rise from 1,250 to 1,400 only once.

<video controls playsinline preload="none" poster="/features/camp.webp" src="/northbound/basecamp.mp4?v=60fps" width="1600" height="900" style="width:100%;height:auto;border-radius:12px" aria-label="Expedition Basecamp, a silent 22-second tour in VaCuus Preview"></video>

[Replay the tour](/docs/basecamp) with a matching build of Preview. The 60 fps capture uses the same scout meshes as Unreal. Run `vacuus.Feature camp` in the game to inspect each suit, answer Juno and plot your own route.

For your own screen, [generate types from Unreal](/docs/project-tools), [record actions and model values](/docs/capture) and [audit the result](/docs/visual-audit). The audit can flag a moving score or repeated gear artwork and save a crop for review.

## Northbound in one command

Give the agent a concrete task. Selecting **Power Cell** should switch the route to
**Detour** and keep **Equip** visible. [Get the preview tool](/docs/preview#choose-a-desktop-build)
once, then run this from the plugin root.

```sh
Intermediate/Preview/vacuus preview Content/DevUI/Northbound/northbound.rml \
  --click gear-cell --frame 90 --expect equip --strict --a11y \
  --out Saved/Preview/cell-kit.png
```

The command clicks the cell and captures frame 90. It fails if Equip has no visible
box, an accessibility check fails or the renderer logs a warning. Read the PNG
to check the detour and the layout. The adjacent JSON report includes each
control’s text, focus state and bounds in view pixels.

[![Power Cell selected, showing the detour and changed speed](/northbound/cell.webp)](/showcase)

This Unreal Engine capture shows the corresponding state. [Record the full preview](/docs/preview#record-motion) or [try the web sample](/showcase). For input routing through Slate, materials and scene effects, check the result in Unreal.

## Test an entire route

With a [source build](/docs/preview#replay-a-scenario) from master, an agent can start a climb, switch input devices, share tea with a teammate and check that the button becomes disabled. It can then answer a radio call and change the player's preferences. Every assertion records what the screen showed at that tick.

[![Trail Console showing the route, altitude profile and game controls in Unreal](/features/trail.webp)](/docs/game-components#trail-console)

```sh
Intermediate/Preview/vacuus batch Tools/Preview/screens.json \
  --columns 4 --out Saved/Preview/review
```

Open `sheet.png` to review the 16 cases at a glance. Give the agent `batch.json` to locate a failing action. It can [trace a winning CSS declaration](/docs/preview#inspect-a-layout), inspect [player bindings](/docs/game-input), test [world markers](/docs/markers) and [compare the result with Unreal](/docs/preview#compare-with-unreal).

## Inspect the running game

With [VaCuus 2.0](/docs/agent-tools#connect-an-mcp-client), an agent can inspect a live view, read styles and game data, send input and capture the result. Enable the local bridge in a development build and connect your MCP client.

```sh
"$UE_EDITOR" "$UE_PROJECT" -game -VaCuusAgent=route -ExecCmds="vacuus.Feature ops"
```

Ask the agent to split a stack between two pockets and check both counts. [Replay the transfer](/docs/agent-tools#replay-in-unreal) in Preview and Unreal to catch regressions. Use [motion checks](/docs/agent-tools#detect-layout-jitter-and-inspect-cost) to check that the counters stay in place as their values change.

[![Summit Ops after a stack transfer in Unreal](/features/ops.webp)](/docs/advanced-game-ui#inventory-transfers)

## Brief your agent

Add the following to your project’s `AGENTS.md` or `CLAUDE.md`.

```markdown
This project uses VaCuus.
Before editing Content/DevUI, read both files.

- Plugins/VaCuus/docs/buyer/ai-guide.md
- Plugins/VaCuus/docs/buyer/rcss-matrix.md
```

## A screen is text on disk

Edit the `.rml` document and its `.rcss` styles under `Content/DevUI`. For a component
written in TSX, [rebuild the bundle](/docs/game-components) after changing the source.
In Unreal the editor watches loose files during PIE. Use `vacuus.ReloadUI` for a runtime reload.
You can review the change with `git diff` and compare the before and after frames.

## Verify each rendered state

| Question | What the agent can check |
| --- | --- |
| Does the engine understand this style? | Look up the property and its grammar in the generated [RCSS matrix](/docs/rcss-matrix). Read file and line warnings in `LogVaCuus`. |
| Does the screen respond to data? | Load a JSON fixture with `--data` and compare its PNG to a clicked state with `--baseline`. The [Field Kit example](/docs/preview#capture-and-test-a-state) shows both commands. |
| Does each device show the right prompt? | Capture the [radio demo](/docs/game-components#check-the-radio-demo) with `--input-device keyboard`, `gamepad` and `touch`. |
| Can a player use the controls? | Check names and focus with `--a11y`. Verify gamepad, touch and input routing [in the running game](/docs/accessibility). |
| Does it fit the budget? | Run the [measurement guide](/docs/perf-guide) at the intended resolution. Inspect game and UI thread times separately. |

For a headless capture of the development sample in Unreal, substitute the editor and project paths below.

```bash
<Engine>/Binaries/<Platform>/UnrealEditor <Project>.uproject \
  -game -RenderOffscreen -ForceRes -resx=1920 -resy=1080 \
  -ExecCmds="vacuus.Northbound, vacuus.M1HUD.AutoShot 120"
```

Use `-ForceRes` to apply the requested resolution offscreen. Separate console commands with commas.
For an automated CPU test run, let the Automation command quit after the suite finishes.

```bash
<Engine>/Binaries/<Platform>/UnrealEditor-Cmd <Project>.uproject \
  -ExecCmds="Automation RunTests VaCuus; Quit" -unattended -nullrhi -nosplash
```

## Runtime boundaries

The plugin runs RmlUi and QuickJS. Bind your data model before loading the document,
handle navigation in the host and use `UVaCuusView` for calls from the game thread.
Read the [setup guide](/docs/setup), [agent guide](/docs/ai-guide) and
[known issues](/docs/gotchas) for the full integration details.

Northbound, standalone capture and the latest [layer effects](/docs/layers) are development features.
Check the documentation in your installed archive for the surface available in your release.
