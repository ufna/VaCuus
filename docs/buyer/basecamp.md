# Expedition Basecamp

> **Requires VaCuus 2.1 or later.** Use the matching version of Preview. For examples and build tools, use the [release source](https://github.com/ufna/VaCuus/tree/v2.4.1) with Git LFS enabled.

Run `vacuus.Feature camp` in a development game viewport to open the Northbound scout's field station. Run it again to close the view. To try the same controls without launching Unreal, run [the recorded tour](#replay-the-tour) in Preview.

## Prepare for the climb

The green tick marks **Icebreaker**, the equipped suit. The scout starts by trying on **Sunburst**. The first screen compares their warmth, agility and capacity.

| Action | What changes |
| --- | --- |
| Select a jacket | The scout models that suit. The bars compare its stats against the equipped set. Signed values show each change. |
| Choose **Equip** | The tick and comparison baseline move to the new suit. **Try next suit** starts another fitting. Escape or Back on the home screen discards an unconfirmed fitting. |
| Drag the scout or use the turn arrows | The scout turns. **Front** restores the original pose. **Zoom** shows the upper body and **Full suit** restores the full figure. |
| Open **Trail map** | Choose Glass Pass, Blue Lake or North Peak by name or pin. Drag to pan and use the wheel or zoom buttons for a closer view. **Track** applies the route. **Cancel** keeps your previous destination. |
| Answer Juno's call | Ask for a weather check to see which suit she recommends, or request a new route. Accept the suggested detour to update the map. **Skip transmission** reveals the current line. |
| Open **Summit cache** | The lid lifts and the total rises from 1,250 to 1,400 star shards. **View reward** shows the contents again without another grant or feedback cue. |
| Toggle **FX** in the top right | Switch off snowfall, interface transitions, animated waveforms, gradual text and particles. The 3D actor has its own animation clock. |

Use the D-pad or arrow keys to move focus and the primary face button or Enter to activate the focused control. From the initial jacket, press Down twice and activate **Quick menu**. You can also press Q on the keyboard. In the wheel, move with the directional controls or point at a sector. Confirm to open its page or try the next suit. Back or Escape dismisses the active panel and restores focus.

The sample keeps the loadout, wallet, route and dialogue state in the view. Reloading the document resets them. In a game, handle equipment changes and reward grants in gameplay code and feed the accepted results back through your model.

## Replay the tour

Use the [Preview setup](preview.md) and run these commands from the plugin root. The shipped bundle works directly. Rebuild after changing TSX or the component library.

```sh
node Web/packages/cli/bin/vacuus.mjs build --app Web/apps/basecamp
node --test Web/apps/basecamp/basecamp.test.mjs

V=Intermediate/Preview/vacuus
doc=Content/DevUI/Basecamp/camp.rml
"$V" preview "$doc" --size 1600x900 --frame 6 --strict --a11y \
  --expect scout --expect equip --out Saved/Preview/Basecamp/home.png
"$V" preview "$doc" --size 1600x900 --strict --a11y --video --video-fps 60 \
  --scenario Web/apps/basecamp/tour.json --out Saved/Preview/Basecamp/tour.png
```

With FFmpeg and libx264 available, the second capture writes a silent 22-second `tour.mp4` at 60 fps, the final PNG and a JSON report. Omit `--video --video-fps 60` to run the same actions and assertions without encoding. The [tour](../../Web/apps/basecamp/tour.json) tries each suit, rotates and zooms the scout, opens the wheel, answers the radio, tracks a detour, explores the map and opens the supply drop.

For short, independent checks, replace `tour.json` with another scenario and use its name for the output. Try `--size 880x495` for compact windows or `--size 2560x1080` for ultrawide.

| Scenario | Checks |
| --- | --- |
| [gear.json](../../Web/apps/basecamp/gear.json) | Comparison values, equip, cancel, rotation by buttons and drag, close-up and full-body poses |
| [trail.json](../../Web/apps/basecamp/trail.json) | Pin selection, zoom, route changes, cancellation and restored focus |
| [wheel.json](../../Web/apps/basecamp/wheel.json) | Device hints, directional selection, the Q shortcut, pointer selection, skipped dialogue and advice for the current route |
| [cache.json](../../Web/apps/basecamp/cache.json) | Cancelling before opening, reward amount, particles and a second visit |
| [quiet.json](../../Web/apps/basecamp/quiet.json) | Instant dialogue, a new destination and a particle-free reveal with FX off |

## How it works

The [document](../../Content/DevUI/Basecamp/camp.rml) loads the shared game styles and the [camp theme](../../Content/DevUI/Basecamp/camp.rcss). A 1600 × 900 stage scales uniformly inside the safe area. The mountain background fills the viewport. The [main screen](../../Web/apps/basecamp/src/camp.tsx) uses `ScreenRouter`, `FocusGroup`, `StatComparison` and device-aware prompts. The [overlays](../../Web/apps/basecamp/src/briefing.tsx) combine `TacticalMap`, `RadialMenu`, `BranchingDialogue`, `Timeline` and `ParticleBurst`. See [gameplay systems](gameplay-systems.md) and [advanced game UI](advanced-game-ui.md) for reusable controls.

The [scout actor](../../Source/VaCuusRender/Private/VaCuusBasecamp.cpp) calls `vacuus.basecampReady()` when its document is loaded. The callback belongs to this demo. It changes the measured image `scout` (ID 73) to `unreal://vacuus-scout` and applies the current fitting. Preview reads the same packed mesh for each suit and renders each intermediate camera pose. It keeps one texture per suit and updates it only when the angle or zoom changes. Older builds without turntable support fall back to three stills. Run the demo in Unreal to see the animated joints, hair and scarf. The theme hides the measured portrait behind open panels so the engine can pause its scene captures. The [scene guide](scene-integration.md#try-the-northbound-scout) explains the model and asset generation.

| Message | Payload | Receiver |
| --- | --- | --- |
| `outfit` | `{index: 0}`, `{index: 1}` or `{index: 2}` | The scout selects Sunburst, Icebreaker or Afterglow for inspection. |
| `inspect` | `{yaw: -42, pitch: 0, spin: 0, zoom: 1.6, panX: 0, panY: 32}` | This example describes a complete turn and zoom. Each animation frame sends only the change in yaw since the previous frame, with absolute zoom and pan. |
| `cue` | `{name: 'reward'}` | The game maps the first reveal to a sound and a short pulse on a supported controller. Preview remains silent. |

The [bundle tests](../../Web/apps/basecamp/basecamp.test.mjs) simulate the host callback and inspect outgoing messages. Verify live animation, the physical controller and sound in a game viewport.
