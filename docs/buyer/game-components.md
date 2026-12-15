# Preact components for games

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

## Dialogue and input prompts

`Typewriter`, `InputPrompt` and `useInputDevice` landed on `master` after 1.7.0. Use a matching plugin, Web package and Preview build.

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
| `vacuus.Feature materials` | Compare the changing power bar with the fixed frames. Both use the same nine-slice Unreal material. |
| `vacuus.Feature radio` | Skip a transmission, change input device or enable instant text. |
| `vacuus.Feature vectors` | Watch the Lottie rays rotate behind the SVG crest. |

The documents live in `Content/DevUI/Features` and `Content/DevUI/RadioLog`. The world and glass scenes place illustrated backdrops in front of the camera when the view opens. The demo assets, model driver and console commands are intended for development builds.
