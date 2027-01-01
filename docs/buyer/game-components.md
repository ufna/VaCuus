# Preact components for games

The source package contains 55 components. [Northbound Expedition](expedition.md) introduces shopping, crafting, quests, save slots, party selection, gestures and transitions. See [advanced game UI](advanced-game-ui.md) for virtual collections, navigation, inventory, safe zones, maps, skill trees and effects. Start with the [trail console](#trail-console) for an interactive example, or go straight to [player controls](#player-preferences-and-controls), [graphics](#live-vector-graphics), [motion](#sequencing-and-motion), [game models](#game-models) or [dialogue](#dialogue-and-input-prompts).

Import components from `@vacuus/preact/game` and link `vacuus-game.rcss` before your theme. The stylesheet ships in the plugin's `Content/DevUI`. Resolve the link relative to your document. Use `href="../vacuus-game.rcss"` when the document lives one directory below the root. Put your own theme and scripts under the project's `Content/DevUI` and use `display:block` for the body and mount element.

```tsx
import { h, render, useState } from '@vacuus/preact';
import { InventoryGrid, Meter } from '@vacuus/preact/game';

function Supplies() {
    const [active, select] = useState('water');
    return <div>
        <InventoryGrid id="items" label="Supplies" selected={active} onSelect={select}
            items={[{id:'water', label:'Water', count:2}, {id:'map', label:'Map', count:1}]}/>
        <Meter id="weight" label="Load" value={3} max={12} unit=" kg"/>
    </div>;
}

render(<Supplies />, document!.getElementById('mount')!);
```

| Component | Props and behavior |
| --- | --- |
| [`MotionButton`](advanced-game-ui.md#gear-relay) | Fixed hit area with optional lift, slide, focus glow, press response and particles. |
| `DepthStack` | Share a perspective camera, tilt and pointer parallax across UI layers. Set dimensions in RCSS. |
| `Layer` | Place artwork at signed `depth` in the enclosing stack. Children draw in document order. |
| `ActionButton` | `id`, `label`, `onPress`, optional `disabled`. Uses a native focusable button. |
| `InventoryGrid` | `id`, `label`, `items`, `selected` and `onSelect`. Items have a stable `id`, `label`, `count` and optional SVG `icon`. Button IDs combine grid and item IDs, as in `items-map`. |
| `Meter` | `id`, `label`, `value`, `max` and optional `unit`. Clamps the displayed value and handles a zero maximum. |
| `ObjectiveList` | `id`, `label` and `items`. Entries have `id`, `label` and `complete`. The list is read-only. |
| `DetailPanel` | `id`, `title`, description as children and `action` with the props of `ActionButton`. |
| `ToastStack` | `id`, `messages` with `id` and `text`, and optional `limit`. Shows the last three by default. The parent owns expiry. |
| `Typewriter` | `id`, `text` and optional `speed`, `skip`, `instant` and `onComplete`. Reveals dialogue one grapheme at a time. |
| `InputPrompt` | `id`, `label`, `bindings` and optional `device`. Displays a keycap or custom SVG for the active device. |

Keep authoritative inventory state in the game and pass it to the components. Local state is enough for prototyping selection and checking feedback. Supply localized labels as text and keep identifiers stable across languages.

## Exercise the FieldKit sample

The demo uses the six inventory and feedback components. It ships prebuilt. To change it, install the Web workspace dependencies and run these commands from the plugin root.

```sh
npm install --prefix Web
node Web/packages/cli/bin/vacuus.mjs build --app Web/apps/field-kit
node Web/packages/cli/bin/vacuus.mjs preview Content/DevUI/FieldKit/kit.rml \
  --click pack --strict --a11y --expect notices --out Saved/Preview/packed.png
```

The first action packs the compass, updates its objective and changes the meter from 8 to 9 kg. The [preview guide](preview.md) checks an independent selection against a JSON fixture. The engine test `VaCuus.Js.Preact.GameComponents` activates two buttons through the actual game DOM adapter.

## Trail console

Open `vacuus.Feature trail` in a game viewport. **Begin climb** starts a three-stage ascent. The marker follows the route while altitude, power and elevation history change. **Crew** shows tied ranks and a shared supply bar. **Radio** offers a branching conversation with timed captions. **Settings** changes motion, dialogue speed, contrast and text size for this view. Switching pages resets the demonstration on the page you left. Settings persist until you close the view.

The Unreal test `VaCuus.Js.Preact.TrailConsole` checks initial focus, spending a supply, switching tabs and reaching the summit with reduced motion. The sample uses a 1600×900 canvas. The commands below run the full interaction and a separate player profile fixture without opening Unreal. Install the Web workspace dependencies and [Preview](preview.md) first. Run from the plugin root.

```sh
node Web/packages/cli/bin/vacuus.mjs build --app Web/apps/trail-console
npm --prefix Web/packages/preact-vacuus test
Intermediate/Preview/vacuus preview Content/DevUI/TrailConsole/trail.rml \
  --size 1600x900 --scenario Web/apps/trail-console/scenario.json \
  --strict --a11y --out Saved/Preview/trail.png
Intermediate/Preview/vacuus preview Content/DevUI/TrailConsole/bindings.rml \
  --size 1600x900 --data Web/apps/trail-console/models.json \
  --scenario Web/apps/trail-console/bindings.json \
  --strict --a11y --out Saved/Preview/bindings.png
```

The first scenario checks device changes, ascent, supply use, a dialogue choice and the summit with reduced motion. The second checks a keyboard binding, a gamepad binding in another slot, reset availability, a visible marker, an edge indicator and a hidden target. Preview reads fixture data. Check actual remapping and persistence in the game.

## Player preferences and controls

Wrap your interface in `PlayerUI`. Pass settings from the current player's save or use local state for a prototype. `PlayerSettings` edits the supplied value and calls `onChange` with the complete next value. The parent owns storage. Use `labels` to translate the four settings and the `increase` and `decrease` actions.

```tsx
import { h, useState } from '@vacuus/preact';
import { PlayerUI, PlayerSettings, defaultPreferences, Typewriter } from '@vacuus/preact/game';

function Options() {
    const [prefs, change] = useState(defaultPreferences);
    return <PlayerUI id="screen" settings={prefs}>
        <PlayerSettings id="prefs" value={prefs} onChange={change}/>
        <Typewriter id="sample" text="The last car leaves in five minutes."/>
    </PlayerUI>;
}
```

- `reducedMotion` settles springs and timelines at their endpoints and reveals dialogue immediately. `instantText` reveals dialogue independently. Both default to false. Game and audio clocks remain under your control.
- `highContrast` applies `.vc-contrast` to the wrapper, using black backgrounds, bright foregrounds and a distinct focus outline. Check custom themes and SVG assets separately.
- `textScale` defaults to 1 and clamps to 0.75–2. The wrapper sets a base size of 16 dp times this factor. Use `em` in your theme for text and control sizes. Reserve space or allow scrolling for long translations. `usePlayerPreferences()` reads the current values so you can rearrange a layout. Trail console shrinks its instruments above 125% to make room for text.
- `pseudoLocalize('Hello {name}')` accents Latin letters, doubles vowels and preserves substitution tokens. Apply it only to visible text. Keep IDs, paths and binding names stable.

| Component | How to use it |
| --- | --- |
| `Toggle` | Pass `id`, `label`, `checked`, `onChange` and optional `disabled`. A named switch exposes the current state via `aria-checked`. |
| `Stepper` | Pass `id`, `label`, `value`, `min`, `max` and `onChange`. Optional `step` defaults to 1. `format` converts values to display text. `decrease` and `increase` localize the action names. Buttons disable at the bounds. |
| `TabBar` | Pass `id`, `items` of shape `{id, label, disabled?}`, `selected` and `onSelect(id)`. Render the selected page in the parent. The tab strip uses focusable buttons with `aria-pressed`. |
| `Leaderboard` | Give `id` and `entries` of shape `{id, name, value}`. Use `ascending` for race times. Ties share a rank. The top `limit` rows default to ten, plus `local` if outside that range. Pass `format` for score units. |
| `Hotbar` | Pass `id`, `onActivate(id)` and `items` using the input prompt props. Add `charges`, `remainingMs` or `disabled` to each item. Positive cooldowns and empty charges block activation. Update time from the game. |
| `SegmentedMeter` | Takes the `Meter` props plus `segments` from 1 to 100. Fractional segments show the exact remaining capacity. |

## Live vector graphics

Give every graphic an `id` and descriptive `label`. The library passes generated geometry to the [SVG renderer](vector-assets.md) and exposes a text alternative. Optional `color` accepts three or six hex digits after `#`. `stroke` controls line thickness. Dimensions are bounded to 8–2048. SVG rasterization costs CPU time when the drawing changes. Quantize a noisy input or sample telemetry before passing it to a graph.

```tsx
<ArcMeter id="fuel" label="Fuel" size={140} value={72} max={100} unit="%" stroke={10}/>
<DialGauge id="speed" label="Speed" value={35} max={60} unit=" km/h" warningAt={0.85}/>
<VectorPath id="route" label="Trail to shelter" width={240} height={100}
    d="M5 95 Q64 50 106 64 T235 7" color="#ffdb42"/>
<LineGraph id="history" label="Recent speed" values={[12, 14, null, 20, 35]} min={0} max={60}/>
<RadarChart id="terrain" label="Terrain" axes={[
    {label:'Ice', value:8, max:10}, {label:'Wind', value:6, max:10}, {label:'Fog', value:3, max:10}
]}/>
```

| Component | Behavior |
| --- | --- |
| `ArcMeter` | `value` clamps to `min` (default 0) and `max`. `start` and signed `sweep` are degrees measured clockwise from the right. Defaults are −90 and 360. |
| `DialGauge` | Same range and units, with a needle and 2–60 tick intervals. Defaults to a 270° sweep from 135°. Set `warningAt` to a fraction of the scale. |
| `VectorPath` | Supply SVG path data in `d` with optional hex `fill`. The component filters path characters and rejects markup and strings longer than 16,384 code units. Use valid path commands from your geometry generator. |
| `LineGraph` | Displays up to 512 recent samples. A `null` or nonfinite value leaves a gap. Omit `min` and `max` for automatic range. |
| `RadarChart` | Draws 3–16 evenly spaced axes in input order. Each axis uses its own maximum. The accessible name includes the labels and readings. |

## Sequencing and motion

`StateMachine`, `Spring` and `Timeline` take a function as their child. The function returns your own UI. Change the Preact `key` to start a fresh run.

```tsx
import { h } from '@vacuus/preact';
import { ActionButton, ArcMeter, Spring, StateMachine, Timeline } from '@vacuus/preact/game';

function Departure({ready}: {ready: boolean}) {
    return <StateMachine initial="idle" states={{
        idle: {start: {to:'running', when:() => ready}},
        running: {finish:'arrived'},
        arrived: {again:'idle'}
    }}>{(state, send) => state === 'running'
        ? <Timeline steps={[
            {id:'lift', to:35, duration:500, easing:'smooth'},
            {id:'cross', to:100, delay:100, duration:900}
        ]} onComplete={() => send('finish')}>
            {sample => <Spring from={0} to={sample.value}>
                {v => <ArcMeter id="trip" label="Trip" value={Math.round(v)} max={100}/>}
            </Spring>}
        </Timeline>
        : <ActionButton id="ride" label={state === 'idle' ? 'Start' : 'Again'}
            disabled={state === 'idle' && !ready}
            onPress={() => send(state === 'idle' ? 'start' : 'again')}/>}
    </StateMachine>;
}
```

- `StateMachine` maps each state to named events. A transition is a target string or `{to, when}`. `send(event)` returns false for missing events, missing targets or failed guards. `onTransition(from, event, to)` observes successful changes. Keep the current state in the supplied table.
- `Spring` follows a scalar `to` and preserves velocity on retargeting. The initial `from` defaults to the target. `frequency` defaults to 3 Hz and `damping` to a ratio of 0.8. A ratio of 1 gives critical damping. `precision` defaults to 0.001. `onRest(target)` runs on settling.
- `Timeline` starts at `from` or zero. `steps` use `id`, `to`, `duration` and optional `delay` in milliseconds. Use `linear`, `smooth` or `out` for `easing`. The child receives `{id, index, value, progress, elapsed, done}`. Use `paused` to hold position or `skip` to finish. A slow frame or skip delivers all crossed `onStep(id)` callbacks in order and `onComplete()` once. Changing the sequence restarts it. Unmounting cancels outstanding frame requests.

## Game models

Bind the player's [input profile](game-input.md) and [world markers](markers.md) before loading a document that uses them. Components read initial snapshots and subscribe to `vacuus.onModelChange` when available. They unsubscribe when the model changes or the component unmounts. Static Preview fixtures need only the initial reads.

```tsx
<InputPrompt id="interact" action="Interact" label="Interact" bindings={{keyboard:'F'}}/>
<PromptButton id="continue" action="Confirm" label="Continue" onPress={resume}/>
<RebindButton id="restore" action="Interact" label="Restore default key"/>
<WorldMarkers id="targets" model="markers"/>
```

- With `action`, `InputPrompt` reads the `controls` model or the supplied `model`. It matches the device and chooses the first bound slot in ascending order. Filter with `slot` or `hardware` when needed. A missing row falls back to `bindings`. An explicit empty key shows `unbound`, which defaults to “Unbound”. Use `keys` for per-key overrides.
- `PromptButton` takes the same prompt props plus `onPress` and optional `disabled`. A native button owns activation and exposes the action name. Its prompt ID ends in `-prompt`.
- `RebindButton` takes `id`, `label`, `action` and an optional `targetKey`. Omit the target to request the registered default. The button emits `rebind` with `{action, key, slot, hardware, profile, previous}` or calls your `onRequest(payload)`. It disables when the row or target is missing or the key is unchanged. The game validates the request and publishes the updated model. Use the same device, slot and hardware filters as the prompt.
- `WorldMarkers` fills a positioned parent and places labels using the model's `Width` and `Height`. The default model is `markers`. Set `showBehind={false}` to suppress targets behind the camera. `formatDistance(metres)` customizes the caption. To drive it locally, pass a `frame` with lowercase `width`, `height` and `markers`. Each marker has `id`, `label`, `x`, `y`, `distance`, `visible`, `offscreen`, `behind` and `angle`. Positive angles turn clockwise from the right. Reserve padding for the longest label at the player's text size.
- Model reads cover up to 4,096 binding rows and 1,024 marker rows per snapshot. Filter large sets in the game before publication.

## Dialogue and input prompts

VaCuus 1.8.0 adds `Typewriter`, `InputPrompt` and `useInputDevice`. Use a matching plugin, Web package and Preview build.

Open `vacuus.Feature radio` in the Unreal console. **Skip** finishes the current transmission, **Next** advances to another line and **Replay** starts the sequence again. **Instant text** reveals the current and subsequent lines in full. Switch between a keyboard and a gamepad to change the prompt without restarting the line.

Here is a single line with a skip button. Mount a new `Transmission` with a different Preact `key` when you advance to another line. This resets the button state even if the same text occurs twice.

```tsx
import { h, useState } from '@vacuus/preact';
import { Typewriter, InputPrompt } from '@vacuus/preact/game';

function Transmission({text, instant, next}: {
    text: string; instant: boolean; next: () => void;
}) {
    const [skip, setSkip] = useState(false);
    const [done, finish] = useState(false);
    const action = done ? 'Next' : 'Skip';
    return <div>
        <Typewriter id="line" text={text} speed={23} skip={skip}
            instant={instant} onComplete={() => finish(true)} />
        <button id="advance" aria-label={action}
            onClick={() => done ? next() : setSkip(true)}>
            <InputPrompt id="confirm" label={action} bindings={{
                keyboard: 'Enter',
                gamepad: 'Gamepad_FaceButton_Bottom',
                touch: 'Touch1'
            }} />
        </button>
    </div>;
}
```

![Northbound Radio Log in Unreal Engine 5.9 with the Enter key to skip a transmission and an Instant text option](https://vacuus.ufna.dev/features/radio.png)

### Typewriter

`speed` defaults to 32 extended grapheme clusters per second. Combining marks, emoji sequences, flags and Indic conjuncts stay together. The first cluster appears on the next animation frame. A late frame catches up using the view clock. Replacing `text` or unmounting cancels the previous frame request. Supply text directly, including newlines. Strings such as `<b>` and `{{player}}` remain literal.

- Set `skip` to finish one line. Reset it before starting the next one.
- Bind `instant` to the player's reduced motion or instant dialogue setting. The game supplies this preference. A nonpositive or nonfinite speed also shows the full line immediately.
- `onComplete(reason)` runs once when a line finishes. The reason is `'complete'`, `'skipped'` or `'instant'`. Replacing an unfinished line cancels its callback. Turning off instant text leaves a finished line visible.

The [Slate accessibility snapshot](accessibility.md) reads the full line from `aria-label` immediately. The animated text is hidden from the accessibility tree. Keep the text block visible with a nonzero area, including before the first animation frame. The supplied `.vc-typewriter` rule reserves one line. Reserve more space in your theme for long dialogue.

### Rich text, choices and subtitles

`RichText`, `Typewriter`, `Dialogue` and `Subtitles` accept a string or an array of literal strings and styled runs. A run can set `tone` to `accent`, `muted` or `warning` and use `emphasis` for underlining. If a style boundary falls inside one grapheme, the first code point determines the style for the entire cluster.

```tsx
<RichText text={['Wind ', {text:'increasing', tone:'warning'}]}/>
<Dialogue id="radio" lineId="ridge-1" speaker="Mira"
    text={['Meet at the ', {text:'east ridge', tone:'accent', emphasis:true}, '.']}
    choices={[{id:'go', label:'On my way'}, {id:'stay', label:'Wait for me'}]}
    onSelect={reply => sendReply(reply)}/>
<Subtitles id="captions" time={playbackMs} cues={[
    {id:'noise', start:0, end:900, sound:true, text:'Radio crackles'},
    {id:'voice', start:800, end:2500, speaker:'Mira', text:'Can you hear me?'}
]}/>
```

`Dialogue` shows **Skip** while revealing text and presents the choices when it finishes. If you omit choices, **Next** calls `onSelect()` without an ID. The parent chooses the next line. Change `lineId` for a new exchange even if the same text repeats. Optional props include `portrait`, `speed`, `instant`, `skip`, `onComplete`, `confirm` (input prompt props), `skipLabel` and `nextLabel`.

`Subtitles` follows a supplied playback time in milliseconds. Cues include their start and exclude their end. Seeking backwards and overlapping speakers work directly from that clock. `limit` defaults to the three most recently started active cues. Set `sounds={false}` to hide sound descriptions or `enabled={false}` to hide all captions.

### InputPrompt

Supply the actual bindings from your game. The prompt displays them. Bind the input actions in your game and use an accessible button for clicks or activation. A standalone prompt exposes the action and key together, such as “Jump, Space bar”. A containing button exposes its own accessible name.

| Binding | Default display |
| --- | --- |
| `keyboard` (required) | Keyboard keys and mouse buttons. Examples include `SpaceBar`, `LeftShift`, `LeftMouseButton` (LMB) and `RightMouseButton` (RMB). |
| `gamepad` | Face buttons use A, B, X and Y for bottom, right, left and top. Shoulder buttons, triggers, sticks and D-pad directions have short captions. |
| `touch` | `Touch1` displays “Tap”. |

A missing device binding uses `keyboard`. An unknown key displays its name. For custom layouts or localization, override the visible `caption`, spoken `name`, or supply an SVG `icon` relative to the document. Use `.vc-keycap`, `.vc-prompt-icon` and `.vc-prompt-label` to style them.

```tsx
<InputPrompt id="aim" label="Aim" bindings={{
    keyboard: {key: 'RightMouseButton', caption: 'RMB', name: 'Right mouse button'},
    gamepad: {key: 'Gamepad_LeftTrigger', icon: 'keys/trigger.svg', name: 'Left trigger'},
    touch: {key: 'Touch1', caption: 'Hold', name: 'Touch and hold'}
}} />
```

Use `device="gamepad"` to pin a prompt in a controller settings screen. Omit it to follow the current view. For other device-specific UI, import `useInputDevice` from `@vacuus/preact/game`. It reads `vacuus.inputDevice()`, subscribes with `vacuus.onInputDeviceChange` and unsubscribes on unmount. It returns `'keyboard'` for keyboard and mouse, `'gamepad'` for a controller or `'touch'` for a touch screen. Older hosts without the device API default to `'keyboard'`.

### Check the radio demo

From the plugin root, with the Web workspace dependencies and [Preview](preview.md) installed, run the following commands.

```sh
node Web/packages/cli/bin/vacuus.mjs build --app Web/apps/radio-log
npm --prefix Web/packages/preact-vacuus test
Intermediate/Preview/vacuus preview Content/DevUI/RadioLog/radio.rml \
  --input-device gamepad --frame 165 --strict --a11y \
  --expect radio-key --out Saved/Preview/radio.png
```

The report shows `Skip, Gamepad A` on `radio-key` and the full sentence on `radio-line` while the visible sentence is still incomplete. Add `--click radio-next` for the completed line or `--click radio-instant` for instant text. Use `--input-device keyboard` or `--input-device touch` to check the other prompts.

The QuickJS implementation follows [Unicode 17 extended grapheme boundaries](https://www.unicode.org/reports/tr29/tr29-47.html#Grapheme_Cluster_Boundaries) without requiring `Intl.Segmenter`. To verify the segmentation rules, download [GraphemeBreakTest.txt](https://www.unicode.org/Public/17.0.0/ucd/auxiliary/GraphemeBreakTest.txt) and run `node Web/packages/preact-vacuus/tools/check-graphemes.mjs /path/to/GraphemeBreakTest.txt`.

## Northbound

Run `vacuus.Northbound` in the in-game console to play. Choose **Play Demo** for a loop, or start directly with `vacuus.Northbound auto`. Running the console command again closes the overlay. Use **Stop Demo** to return to the manual kit.

| Action | Mouse | Keyboard |
| --- | --- | --- |
| Select equipment | Click a card | 1–6, A/D or left/right |
| Start the ascent | Equip | Enter or Space |
| Trigger a boost | Boost | Enter or Space |
| Return to the kit | Gear or Back to Gear | Backspace |

Positive range opens the shortcut. Higher range widens the yellow target, and speed changes the trip time. Trigger a boost when the white marker reaches yellow. Each of three gates allows one attempt. A hit saves 0.30 seconds. The demo keeps its state locally and uses the same inputs for scoring during automatic playback.

The two RML entry points share one Preact bundle, geometry and timeline. The stage fits a 1600×900 canvas to the viewport, centering it on other aspect ratios. The scene uses original generated illustrations, a six-item PNG atlas, SVG art and Barlow Condensed Black Italic. The game loop updates the existing scene nodes through `requestAnimationFrame`. The [preview guide](preview.md#record-motion) shows how to render the full loop.

After installing Web dependencies, rebuild the bundle from the plugin root. Running the standalone game logic tests requires Node 22.18+ with TypeScript stripping.

```sh
node Web/packages/cli/bin/vacuus.mjs build --app Web/apps/northbound
node --test Web/apps/northbound/expedition.test.mjs
Intermediate/Preview/vacuus preview Content/DevUI/Northbound/northbound.rml \
  --frame 90 --click gear-cell --expect equip --strict --a11y --out Saved/Preview/cell-kit.png
```

In Unreal, `VaCuus.Js.Preact.Northbound` checks the bundle and its controls. Use `vacuus.Click gear-cell` followed by `vacuus.Click equip` to exercise pointer routing at the current resolution.

## Feature demos

Build the current source in a C++ project and open a game viewport. Use a stationary camera with a 16:9 viewport to match the gallery. Enter one command below in the Unreal console. Run the same command again to close the overlay, or enter another to switch scenes.

| Console command | What to try |
| --- | --- |
| `vacuus.Feature hud` | Watch the race gauge and speed change together. The C++ demo model drives both readings from the same 0–100 sweep. |
| `vacuus.Feature input` | Move focus with Tab. Press Enter or click a relic to change the preview. |
| `vacuus.Feature world` | Move the camera after the terminal appears. The departure board stays in the world while the station name stays in the viewport. |
| `vacuus.Feature glass` | Pause the simulated radio display. The backdrop filter blurs the scene within the rounded panel. |
| `vacuus.Feature lab` | [Material Lab](material-lab.md) cycles through six animated UI materials with Power and Tint controls. |
| `vacuus.Feature prism` | Compare an [Unreal material filter](native-materials.md) on a UI group and on the live world behind the panel. |
| `vacuus.Feature materials` | Compare the changing power bar with the fixed frames. Both use the same nine-slice Unreal material. |
| `vacuus.Feature vault` | [Open a reward chest](scene-integration.md#open-a-reward-chest), freeze its Niagara burst and switch backgrounds. |
| `vacuus.Feature scene` | Drag the crystal in the [live scene](scene-integration.md), then restart automatic rotation. |
| `vacuus.Feature camp` | [Equip the scout](basecamp.md), answer a call and open the summit cache. |
| `vacuus.Feature relay` or `vacuus.Feature relay world` | [Preview a module](advanced-game-ui.md#gear-relay), inspect its layers and equip it with a particle burst. |
| `vacuus.Feature ops` | Set a waypoint, split supplies, browse 10,000 survey sites and unlock skills. |
| `vacuus.Feature trail` | Start the ascent, share supplies, answer the radio and test player preferences. |
| `vacuus.Feature radio` | Skip a transmission, change input device or enable instant text. |
| `vacuus.Feature vectors` | Watch the Lottie rays rotate behind the SVG crest. |

The documents live in `Content/DevUI/MaterialLab`, `Content/DevUI/Features`, `Content/DevUI/Basecamp`, `Content/DevUI/SummitOps`, `Content/DevUI/TrailConsole` and `Content/DevUI/RadioLog`. The world and glass scenes place illustrated backdrops in front of the camera when the view opens. The demo assets, model driver and console commands are intended for development builds.
