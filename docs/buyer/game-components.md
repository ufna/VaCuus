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

Keep authoritative inventory state in the game and pass it to the components. Local state is enough for prototyping selection and checking feedback. Supply localized labels as text and keep identifiers stable across languages.

## Exercise the sample

The demo uses all six components. It ships prebuilt. To change it, install the Web workspace dependencies and run these commands from the plugin root.

```sh
npm install --prefix Web
node Web/packages/cli/bin/vacuus.mjs build --app Web/apps/field-kit
node Web/packages/cli/bin/vacuus.mjs preview Content/DevUI/FieldKit/kit.rml \
  --click pack --strict --a11y --expect notices --out Saved/Preview/packed.png
```

The first action packs the compass, updates its objective and changes the meter from 8 to 9 kg. The [preview guide](preview.md) checks an independent selection against a JSON fixture. The engine test `VaCuus.Js.Preact.GameComponents` activates two buttons through the actual game DOM adapter.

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
| `vacuus.Feature vectors` | Watch the Lottie rays rotate behind the SVG crest. |

The documents live in `Content/DevUI/Features`. The world and glass scenes place illustrated backdrops in front of the camera when the view opens. The demo assets, model driver and console commands are intended for development builds.
