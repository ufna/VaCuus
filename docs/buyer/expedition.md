# Northbound Expedition

[Play in your browser](https://vacuus.ufna.dev/play/) with WebGPU on desktop.
Drag the scouts or use the arrows to turn them. The [UE 5.9 setup guide](setup.md#webgpu-on-ue-5-9) covers building the Wasm version.

**Requires VaCuus 2.3 and the matching Preview.** Run `vacuus.Feature expedition` in a development game viewport. Run the command again to close it. The standalone [Preview](preview.md) can play the whole expedition without Unreal.

Start with **Enter camp**, then open **Market**. Buy a power cell and craft a trail beacon using the rope you already have. Open **Quests** to collect the crafting reward. Return to **Crew** and launch the crossing. Hit **Boost** as the white marker sweeps through gold. Each of the three gates accepts one attempt.

## The nine screens

| Screen | What you can do |
| --- | --- |
| Main menu | Enter camp, load a previous expedition or change player settings. The destination and forecast reflect your last route selection. |
| Crew | Choose a leader, cycle the party size from one to three, dress each scout and rotate the team. Select a jacket directly, flick the outfit strip or use the wheel. The time-of-day button changes the light and weather. |
| Map | Pick Amber Ridge, Mirror Lake or Starfall Peak. Pan the zoomed map, change the departure time and check the wind, temperature, visibility and recommended suit. Zoom follows the selected destination. A drag takes over immediately. Change routes by pin or by pressing the destination name, even at 8× zoom. |
| Market | Spend shards on rope or cells. Craft a beacon with one of each. The pack holds nine ropes, nine cells and three beacons. A failed trade leaves every count unchanged. |
| Quests | Claim each reward once. Crafting a beacon earns 110 shards, completing a trip earns 150 and three successful signals across trips earn 240. The record panel shows your best score. |
| Saves | Store or load the party, outfits, supplies, shards, destination, weather, record and quest progress in one of three slots. Press Save twice on an occupied slot to replace it. |
| Settings | Toggle motion, high contrast, haptics and VSync. Cycle volume and the frame cap. Apply, then confirm within 15 seconds. Revert, leave before confirmation or wait for timeout to restore your previous options. |
| Crossing | Guide the cable car through three timing gates in nine seconds. Pause to resume or abandon the crossing. Abandoning preserves your beacon and leaves your score unchanged. |
| Results | Check signals, personal record and rewards. Retry the current route, return to camp or open Quests. A completed trip consumes one beacon if available. |

**The leader changes the trip.** Lumi widens the target, Rio brings back a cell if there's space and Ivy earns 40 extra shards. Extra party members, a matching jacket and a beacon make timing easier. Higher routes and later departure times narrow the target and pay more. Three clean signals at Starfall Peak on a polar night score 3,100 points.

Use the D-pad or arrow keys to navigate, then press the primary face button or Enter. From the selected scout, move right into the outfit strip, left or right to dress the scout, up to rotate, or down to launch. Press Space to boost during a crossing. Back or Escape pauses the crossing or returns to the preceding section. Tap or click the controls to play without a keyboard. Drag a scout to turn the team. The main menu's Select prompt changes with the input device.

## What runs where

The [document](../../Content/DevUI/Expedition/expedition.rml) loads the compiled [Preact app](../../Web/apps/expedition/src/expedition.tsx). Preview uses the included panorama and renders the three characters from the same packed meshes as Basecamp. A turn rotates the entire party. Two scouts can wear the same suit and keep different poses. The renderer caches at most nine turntable textures, one for each combination of three suits and three positions. Each texture holds a 1024×1024 RGBA image and updates only when the pose changes. Hosts without turntable support use the bundled stills. Saves and confirmed settings in Preview last until the document closes. Graphics, sound and haptic options require the game host to affect real devices.

In Unreal the host supplies a live party capture and a looping sky movie when a decoder is available. The scene and video become ready independently. The [bridge](../../Web/apps/expedition/src/bridge.ts) receives readiness, setting changes and slot data. It keeps a pending write separate from the last readable save. The game stores local progress in three `USaveGame` slots and can apply real display preferences. **Confirm** persists those preferences. See [Unreal integration](expedition-integration.md) for the components, callbacks, event fields and platform limits.

The [sample model](../../Web/apps/expedition/src/model.ts) handles progression in the UI for easy replay. It validates version 1 saves, including integer bounds and claimed objectives. For multiplayer or real purchases, keep the wallet, inventory, grants and validation on the authoritative game or server.

## Replay and verify

Run from the plugin root after [setting up Preview](preview.md). The committed bundle works directly. Rebuild when changing app or component source.

```sh
node Web/packages/cli/bin/vacuus.mjs build --app Web/apps/expedition
npm --prefix Web/packages/preact-vacuus test
npm --prefix Web/apps/expedition test

V=Intermediate/Preview/vacuus
doc=Content/DevUI/Expedition/expedition.rml
dir=Saved/Preview/Expedition
mkdir -p "$dir"
"$V" preview "$doc" --size 1600x900 --frame 6 --strict --layout --a11y \
  --expect prepare --out "$dir/menu.png"
for run in career controls gestures profiles settings crew tour; do
  "$V" preview "$doc" --size 1600x900 --strict --layout --a11y --contrast 4.5 \
    --scenario "Web/apps/expedition/$run.json" --out "$dir/$run.png" || exit 1
done
```

For a video, use `--video --video-fps 60` with the tour scenario and an output path ending in `.png`. Preview uses FFmpeg with libx264 to write a silent MP4 alongside the PNG and JSON report. The timing assertions use the default 60 Hz simulation.

| Scenario | Checks |
| --- | --- |
| [career](../../Web/apps/expedition/career.json) | Missing ingredients, successful crafting, duplicate claim protection, a perfect Mirror Lake run, all rewards and a save with 1,130 shards |
| [controls](../../Web/apps/expedition/controls.json) | Gamepad focus, outfit changes, turn controls, pause and abandon, Back, touch and keyboard prompt changes |
| [gestures](../../Web/apps/expedition/gestures.json) | Drag selection, per-scout outfits, party resizing, manual map panning, route changes during zoom and a whiteout forecast |
| [profiles](../../Web/apps/expedition/profiles.json) | Save replacement confirmation, load, leader restoration and retargeting a transition before the screen changes |
| [settings](../../Web/apps/expedition/settings.json) | Editing, explicit rollback, confirmed preferences, reduced motion and a timed rollback |
| [crew](../../Web/apps/expedition/crew.json) | All nine outfit and position combinations, duplicate suits and a mid-turn reversal |
| [tour](../../Web/apps/expedition/tour.json) | A continuous round trip from the menu through a 3,100-point crossing to a saved expedition |

The app tests cover model validation and scoring. When the standalone renderer is installed, the viewport tests also replay map drags in Summit Ops and Basecamp, hub cancellation in Basecamp and outfit gestures in Expedition at 880×495, 1600×900 and 2560×1080.

## Use the components in another game

Import from `@vacuus/preact/game`. Link [the game theme](../../Content/DevUI/vacuus-game.rcss), then copy the relevant rules from [widgets.rcss](../../Content/DevUI/Expedition/widgets.rcss) and size the containers in your own stylesheet. The sample uses a 1600×900 canvas centered in `SafeArea`. Apply its transform once. Pointer coordinates already account for RCSS transforms.

| Component | Contract |
| --- | --- |
| `SceneTransition` | Pass the requested `target` and render the visible scene through the child function. A new target can interrupt either half of the transition. The previous screen stays mounted until the curtain closes. `onSwap` starts the next scene, `onRest` can start another transition and `onInterrupt` reports a superseded request. Use `paused`, a duration in milliseconds or a custom `curtain(cover)`. |
| `MomentumRail` | Supply labelled items, a selected index, local dimensions, spacing and `onChange`. The rail estimates velocity while dragging, clamps the destination and settles with a spring. Holding still dissipates momentum. Reduced motion removes the fling and animation. |
| `PartyRoster` | Pass members, the leader ID and `onLead`. Store the selected leader and each member's outfit separately. |
| `TradePanel` | Pass a balance, limits and offers. `onTrade` receives the offer and the result of `exchange`. Check `result.ok` before applying the proposed balance. A failed exchange identifies a missing resource, capacity limit or invalid amount. |
| `QuestBoard` | Supply objective IDs, current and target counts, rewards and claimed flags. `onClaim` receives an eligible ID. Recheck eligibility in the state update before awarding it. |
| `SaveSlots` | Provide each slot's title, summary, occupancy and busy flag. Implement `onRead` and `onWrite` in the host. A busy slot disables both actions. Empty slots disable Load. |
| `RouteConditions` | Pass an icon, summary and formatted temperature, wind and visibility strings. The forecast appears in a status region. |

The [camp screens](../../Web/apps/expedition/src/camp.tsx) show how these controls share directional focus links. The [crossing](../../Web/apps/expedition/src/ascent.tsx) uses elapsed frame time and stops the clock while paused. [Player preferences](game-components.md) disable decorative motion and transitions independently of the timing challenge.
