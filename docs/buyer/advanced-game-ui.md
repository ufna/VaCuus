# Advanced game UI

Run `vacuus.Feature ops` in a game viewport to open the Northbound field atlas. Run the command again to close it. The source lives in `Web/apps/summit-ops/src/ops.tsx`. The RML, RCSS, SVG and bundled script ship in `Content/DevUI/SummitOps`.

| Page | Try this |
| --- | --- |
| Atlas | Select a pin, zoom and drag the map. Set a waypoint. The compass moves into the confirmation dialog. Cancel to recover focus or confirm to see the particle burst. |
| Gear | Enable **Split in half**. Drag the cells from pocket 1 to pocket 2, or activate both with the controller. Each pocket now holds four cells. **Last** jumps to the end of a 10,000-item grid. |
| Sites | Navigate the 10,000-row list. Select the last point to move the minimap to North peak. |
| Training | Learn Signal before Shelter. The final node needs both paths. Reset skills to restore eight points. |

Import the components below from `@vacuus/preact/game` and `h`, `render` and hooks from `@vacuus/preact`. Link `vacuus-game.rcss` before your theme. See the [component guide](game-components.md) for setup, player preferences and the other controls.

## Virtual lists and grids

Use a fixed row height in local, untransformed pixels. The viewport scrolls a spacer of the full logical height. Only visible rows and a small margin of extra rows mount. Your callback retrieves one item at a time and may read a local array, generate a row or use a cached game snapshot.

```tsx
function Archive() {
    const [selected, select] = useState(0);
    const [jump, seek] = useState({index: 0, key: 0});
    return <div>
        <ActionButton id="last" label="Last"
            onPress={() => seek({index: 9999, key: jump.key + 1})}/>
        <VirtualList id="sites" label="Survey points" count={10000}
            height={480} rowHeight={60} overscan={2}
            scrollToIndex={jump.index} seekKey={jump.key}
            selected={selected} onSelect={select}
            itemLabel={i => 'Point ' + (i + 1)}>
            {i => 'Point ' + (i + 1)}
        </VirtualList>
    </div>;
}
```

Use `VirtualGrid` with the same props plus `columns`. The sample grid uses six columns, 120 px rows and a 480 px viewport. Indices start at zero. Each cell has the ID `<id>-<index>`. Pass `itemKey(index)` for a stable data identity when sorting. Keep selection and edits in the parent because a row unmounts when it leaves the rendered range.

- With `onSelect`, cells are native buttons. Return text or display content. Omit `onSelect` for plain containers, including rows that own their own controls. `selected` is controlled.
- The wheel and scrollbar drive the native `scroll` event. Changing `scrollToIndex` seeks to that row, clamped at the end. Change `seekKey` to repeat the same request after manual scrolling. Initial seeks allow for the host's delayed layout.
- Arrow keys move between adjacent selectable cells. Home, End, Page Up and Page Down also work. Supply `exit(direction, index)` to return the ID of an outside control at a boundary. The last row may be incomplete.
- `onRange` receives the mounted interval `[start, end)` and the inclusive visible interval `firstVisible` through `lastVisible`. An empty list has `lastVisible = -1`. The pure helper `virtualRange({count, columns, height, rowHeight, overscan}, scrollTop)` returns the same math without mounting.
- For a viewport height **H**, row height **R**, column count **C** and overscan **O**, the upper bound is `(ceil(H/R) + 1 + 2O) × C` cells. The extra row covers a fractional first row. Overscan defaults to two rows on each side and clamps to 0–32. Columns clamp to 1–128. Keep cell padding and borders inside the supplied dimensions.

The last page of the sample mounts 10 list rows or 34 grid cells. Verify this in the Preview report by counting the IDs matching `^sites-[0-9]+$` or `^stock-[0-9]+$`. The counts include the extra rows outside the visible viewport.

## Controller focus and screen history

`FocusGroup` receives an ordered list of **element IDs**. Buttons need `tab-index:auto` in RCSS. The D-pad and repeated stick navigation arrive as arrow keys. The primary face button maps to Enter. Native activation still calls the same click handler used by the mouse.

```tsx
<FocusGroup id="tools" ids={['map', 'pack', 'skills']} columns={3}
    wrap initial="map" onMove={id => showHint(id)}>
    <ActionButton id="map" label="Map" onPress={showMap}/>
    <ActionButton id="pack" label="Pack" onPress={showPack}/>
    <ActionButton id="skills" label="Skills" onPress={showSkills}/>
</FocusGroup>
```

Set `columns` for a regular grid or supply explicit edges such as `links={{map:{right:'pack', down:'skills'}}}`. Use `explicitOnly` when unspecified directions should bubble to an outer group. Navigation skips disabled targets and stops on a cycle. `initial` requests visible focus after layout. Give your focused controls a clear `:focus` or `:focus-visible` rule.

`ScreenRouter` owns the history of one view. Give every screen and control a unique ID, including across screens that can coexist in the stack.

```tsx
<ScreenRouter id="router" initial="home" screens={{
    home: {
        focus: 'open',
        render: nav => <ActionButton id="open" label="Set waypoint"
            onPress={() => nav.push('confirm', 'open')}/>
    },
    confirm: {
        modal: true, focus: 'close',
        render: nav => <ActionButton id="close" label="Cancel" onPress={nav.back}/>
    }
}}/>
```

- `push(name, originId?)` saves the current focus if you omit the origin ID. `back()` restores that control after layout, falling back to the screen's preferred `focus` and then its first available control. Keyboard Escape and the host's `vacuusback` event pop a screen when possible.
- `replace(name)` changes the top screen. `reset(name)` discards history. The render callback also receives `current` and `depth`. Missing destinations and duplicate pushes return false. Keep the screen table valid for the entire stack.
- Covered pages stay mounted, retaining local state and scroll position. Ordinary pages hide those below them. A modal keeps the previous page visible under a shade, excludes it from input and accessibility, and cycles Tab and Shift+Tab inside the dialog. Use native buttons or mark custom focusable controls with `data-vc-focus`. Give the dialog a focusable cancel action. Make the router fill the region it controls.
- `onChange(name)` observes navigation. Hidden pages still own their subscriptions. Use `nav.current` to pause expensive work. The optional `overlay(name)` lives above the stack and can hold a persistent shared element.

## Inventory transfers

`InventorySlots` accepts a controlled array of `StackSlot` values. Each slot has a unique `id`, a label, an optional `locked` flag, optional accepted item IDs in `accepts` and an optional `stack`. A stack has `item`, `label`, integer `count`, integer `max` and optional SVG `icon`.

```tsx
function Pockets() {
    const [slots, set] = useState<StackSlot[]>([
        {id:'a', label:'Pocket A', stack:{item:'cell', label:'Cell', count:8, max:12}},
        {id:'b', label:'Pocket B', accepts:['cell']}
    ]);
    return <InventorySlots id="bag" columns={2} slots={slots} quantity="half"
        onChange={next => set(next)} onReject={reason => console.log(reason)}/>;
}
```

Use `quantity="all"`, `"half"` rounded up, or a positive integer. Choose the quantity before selecting the source. Dragging uses the native RmlUi clone. Dropping records the destination, then drag end commits the change. Activating source and destination with Enter follows the same rules. Select the same pocket again or use Escape to cancel.

The pure helper `moveStack(slots, {from, to, amount})` moves, splits, merges or swaps without mutating its input. Merges require room for the whole amount. Swaps require the entire stack and compatible slots in both directions. The helper returns `{ok:true, kind, slots}` on success or `{ok:false, reason}` on rejection. The component also rejects a stale source when its item or count changes. `onChange(next, request)` provides both the proposed UI state and the transfer request. For authoritative inventory, validate the request in gameplay and publish the accepted state back to the view.

## Safe zones, breakpoints and theme tokens

Mount `SafeArea` inside a viewport-sized root. It reads `vacuus.view` on mount and document resize. The host supplies pixel insets under `safeArea`. Missing edges default to zero. Pass `insets` to override individual edges or `view={{width:1280,height:720}}` for fixed dimensions.

```tsx
<SafeArea id="workspace" maxAspect={2.2} compactAt={900}
    tokens={{panel:'#10243e', accent:'#72f5e1', gap:'12dp'}}>
    {layout => <div class={layout.compact ? 'stack' : 'columns'}>
        {layout.ultrawide ? 'Wide map' : 'Map'}
    </div>}
</SafeArea>
```

The child receives `left`, `top`, `width`, `height`, `aspect`, `compact` and `ultrawide`. `maxAspect` centers and limits the usable width. The ultrawide test uses the safe aspect **before** limiting it. Compact uses the resulting width. Defaults are 900 px for `compactAt` and a ratio of 2 for `ultrawideAt`. The wrapper sets `.vc-compact` and `.vc-ultrawide` for RCSS. Use `useViewport()` and `safeLayout(view, options)` for a custom layout.

`defaultTokens` provides `panel`, `border`, `text`, `accent`, `focus`, `gap` and `radius`. The wrapper publishes them as inherited RCSS variables such as `var(--vc-accent)`. Supply colors and lengths in RCSS syntax. A parent `PlayerUI` in high contrast mode overrides the color tokens. Test custom art and fixed-size panels at the player's text scale.

## Maps and skill trees

`MiniMap` and `TacticalMap` share a top-left origin with positive Y downward. Provide a PNG or SVG `image`, the logical `worldWidth` and `worldHeight`, local display `width` and `height`, a `camera` and `pins`. Convert game coordinates into the map's units before rendering.

```tsx
const [camera, update] = useState({x:640, y:360, zoom:1});
<TacticalMap id="atlas" label="Trail" image="topo.svg"
    worldWidth={1280} worldHeight={720} width={640} height={360}
    camera={camera} onChange={update}
    pins={[{id:'base', label:'Base camp', x:159, y:549}]}
    onSelect={id => selectWaypoint(id)}/>
```

`mapProjection(geometry, camera)` computes the same cover scale and clamps the center to keep the image inside the viewport. Zoom spans 1×–8×. Pin coordinates use the original map units. Each has an ID, label and optional SVG `icon` or `hidden` flag. Pins outside the viewport are omitted. Pass `selected` for the active pin. A supplied `heading` places a direction indicator at the camera's requested location, clockwise from the right. The minimap follows the supplied camera. The tactical map adds drag, wheel, arrow keys and zoom buttons. Leave `pointerScale` at 1 for a canvas scaled with RCSS. RmlUi projects events through ancestor transforms before the map receives them. A drag over 80 screen pixels on a 1600 px canvas displayed at 1280 px already covers 100 local pixels. Use `pointerScale` only for an additional input scale imposed outside the RmlUi transform.

`SkillTree` takes `id`, `width`, `height`, `skills`, an array of `owned` IDs, `points` and `onUnlock(id, cost)`. Give each skill a unique `id`, label, center `x` and `y`, an integer `cost` and optional `icon` and `requires` IDs. Supply an acyclic graph. The component draws connectors, computes directional links from the layout and checks every prerequisite and the point balance. `onInspect(id, state)` handles activation of unavailable or owned skills. The game applies purchases. `skillState(skill, owned, points)` returns `owned`, `locked`, `unaffordable` or `available`. Use `format(skill, state)` to localize accessible names.

## Shared elements and particles

Keep a single `SharedElement` mounted inside the router's `overlay`. Change `bounds` between routes to move the same visual subtree. Coordinates are local to the overlay. A target change halfway through starts from the current rectangle. `duration` defaults to 300 ms.

```tsx
<SharedElement id="compass" bounds={open
    ? {left:707, top:238, width:186, height:186}
    : {left:136, top:388, width:225, height:225}}>
    <svg src="../FieldKit/compass.svg" style={{width:'100%', height:'100%'}}/>
</SharedElement>
```

`ParticleBurst` emits up to 96 particles from the center of a positioned parent. Supply a numeric `seed` for a reproducible burst. Change it to replay. Configure `count`, `colors`, `duration` in ms, initial `power` in px/s and downward `gravity` in px/s². `onComplete` runs when the burst ends. Both effects are decorative and hidden from assistive technology. Under reduced motion the shared element snaps to its destination and the burst completes without particles.

## Gear Relay

VaCuus 2.7 adds animated controls and world-space effect anchors. Try the same loadout in two modes. Run either command again to close its scene. Equipment changes only live for this session.

| Command in a game viewport | What you can inspect |
| --- | --- |
| `vacuus.Feature relay` | One UI view. A spring rotates three RCSS planes, pointer motion adds parallax and the button emits a seeded burst. Also runs in Preview. |
| `vacuus.Feature relay world` | Four world meshes. One receives pointer input. Three more carry the chassis, lens and payload. The overlay contains the header and status. Niagara fires from the selected button. |

Hover or use **Up** and **Down** to inspect a module. The green check stays on the equipped item. Click or press **Enter** to equip it. **Layers** separates the planes. **FX off** skips the transitions, continuous animation and sparks. In world mode, **L** toggles the layers and **F** toggles effects. The world demo also maps D-pad up and down to selection, the bottom face button to equip, left to layers and top to effects.

### VaCuus Motion

Import the controls from `@vacuus/preact/game` and link `vacuus-game.rcss` before your theme. Give the button and the stack explicit sizes in RCSS. The [Gear Relay source](../../Web/apps/relay/src/relay.tsx) shares the same button and artwork across both modes.

```tsx
import { h } from '@vacuus/preact';
import { MotionButton, DepthStack, Layer, Spring } from '@vacuus/preact/game';

function Inspect({expanded, toggle}: {expanded:boolean; toggle:()=>void}) {
    return <div>
        <MotionButton id="inspect" measureId={42} hover="lift" focus="glow"
            press="spring" particles="gold-sparks" onClick={toggle}>Inspect</MotionButton>
        <Spring to={expanded ? 1 : 0}>{t =>
            <DepthStack id="stack" perspective={1400} yaw={-35*t} parallax>
                <Layer id="back" depth={-120*t}>Housing</Layer>
                <Layer id="front" depth={120*t} facing={0}>Payload</Layer>
            </DepthStack>}
        </Spring>
    </div>;
}
```

- `MotionButton` keeps the native button stationary. Its inner face moves on hover and focus. Choose `lift`, `slide` or `none` for `hover`. The `focus` and `press` defaults are `glow` and `spring`. Either can be set to `none`. Use `label` for icon-only controls, `pressed` for toggles and `disabled` to prevent activation.
- `particles` accepts `gold-sparks`, `ice` or `ember`. Omit the prop for no burst. Set `origin={[.9,.5]}` for an emitter near the right edge. Each click replaces the last burst on that button. Use `ParticleBurst` directly for custom trajectories.
- `DepthStack` uses pixels for perspective distance, degrees for pitch and yaw. `parallax` adds up to eight degrees of spring-smoothed tilt based on pointer position in the view. A number sets the limit up to 30 degrees. `Layer` accepts signed `depth` in pixels. Positive values come forward. Set `facing={0}` to cancel the stack yaw on a label. Draw back to front in document order. These planes share one UI view and do not write scene depth.
- `PlayerUI` with `settings={{reducedMotion:true}}` disables button motion, particle bursts and pointer tilt. A spring settles at its target. Keep a visible selection indicator, as in the sample.

### Attach Niagara to a world button

Add a `vacuus-measure="42"` attribute in RML or pass `measureId={42}` to `MotionButton`. Attach a movable Niagara component directly to the world panel, use relative location and turn off auto activation. Register both components before binding. In Blueprint, use **Bind Panel Effect**, **Get Panel Anchor** and **Unbind Panel Effect** on the VaCuus world component.

```cpp
// Panel is a UVaCuusWorldComponent. Sparks is a registered UFXSystemComponent child.
const FVector2D Anchor(.9, .5);
FVector Local;
if (Panel->BindPanelEffect(Sparks, 42, Anchor, 6.f) &&
    Panel->GetPanelAnchor(42, Anchor, 6.f, Local))
{
    Sparks->Activate(true);
}
```

A successful bind accepts the relationship even if layout is pending. The game thread reads the latest published box before actor ticks. **Get Panel Anchor** returns false until the box is available. The normalized anchor ranges from top left `(0,0)` to bottom right `(1,1)`. The depth offset is along local +X in panel units. Use measure ID `-1` for the whole panel. Missing targets hide the effect. Rebinding moves it and unbinding restores the original relative location and visibility. The owner controls activation and lifetime. Use a local-space emitter if already emitted particles should follow as well.

The [world rig](../../Source/VaCuusRender/Private/VaCuusRelay.cpp) uses the normal material pass for the dock so translucent particles draw in front. The artwork uses late composition with collision disabled. The demo loads the optional Niagara RadialBurst template in an uncooked UE editor session. If the template or Niagara is missing, it switches to screen particles on the dock. For a packaged game, reference your own cooked system. [Aurora Vault](scene-integration.md#open-a-reward-chest) demonstrates a separate scene capture with refraction.

### Reproduce Gear Relay

Launch an uncooked project with the plugin enabled and a local player. The editor build creates a fjord scene and restores the previous camera on exit.

```sh
"$UE_EDITOR" "$UE_PROJECT" /Engine/Maps/Entry -game -ExecCmds="vacuus.Feature relay world"
```

Add `-VaCuusRelayTour` to drive six timed controller rays through collision and panel input. The log records hits on layers (103) and equipment (101, 102, 100). Add `-VaCuusRelayUIFX` to check the fallback. For frame capture, use `-VaCuusRelayTour -VaCuusRelayFrames -benchmark -fps=60 -seconds=9.3`. This writes a sequence of PNG files with the HUD to the project's screenshot directory. Allow space for several hundred frames.

Run these commands from the plugin root for the **screen** demo and its Preview tour.

```sh
node Web/packages/cli/bin/vacuus.mjs build --app Web/apps/relay
Intermediate/Preview/vacuus preview Content/DevUI/Relay/relay.rml \
  --scenario Web/apps/relay/check.json --size 1600x900 --strict --layout --a11y \
  --stable shard --stable core --stable dial --out Saved/Preview/relay-check.png
Intermediate/Preview/vacuus preview Content/DevUI/Relay/relay.rml \
  --scenario Web/apps/relay/tour.json --size 1920x1080 --video --video-fps 60 \
  --out Saved/Preview/relay-tour.png
```

## Reproduce the checks

Install the Web workspace dependencies and [Preview](preview.md). From the plugin root, run the following commands.

```sh
node Web/packages/cli/bin/vacuus.mjs build --app Web/apps/summit-ops
npm --prefix Web/packages/preact-vacuus test
Intermediate/Preview/vacuus preview Content/DevUI/SummitOps/ops.rml \
  --strict --a11y --scenario Web/apps/summit-ops/virtual.json --out Saved/Preview/ops-grid.png
Intermediate/Preview/vacuus preview Content/DevUI/SummitOps/ops.rml \
  --strict --a11y --scenario Web/apps/summit-ops/focus.json --out Saved/Preview/ops-focus.png
Intermediate/Preview/vacuus preview Content/DevUI/SummitOps/ops.rml \
  --strict --a11y --scenario Web/apps/summit-ops/operations.json --out Saved/Preview/ops-skills.png
```

Use `--size 2560x1080` for ultrawide or `--size 880x495` for compact. The focus scenario drives keys without forcing a focus target. The operations scenario exercises the two-activation alternative to drag. Test physical controller routing, drag gestures and platform insets in Unreal as well.
