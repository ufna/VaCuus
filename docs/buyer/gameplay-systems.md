# Gameplay systems

> **Requires VaCuus 2.1 or later.** Use the matching version of Preview. For examples and build tools, use the [release source](https://github.com/ufna/VaCuus/tree/v2.4.1) with Git LFS enabled.

Import the controls from `@vacuus/preact/game` and hooks and `h` from `@vacuus/preact`. Link both stylesheets before your theme. These paths assume the document sits one directory below `Content/DevUI`.

```html
<link type="text/rcss" href="../vacuus-game.rcss"/>
<link type="text/rcss" href="../vacuus-systems.rcss"/>
```

The [component guide](game-components.md) covers the Preact mount, player preferences and game bindings. See [advanced game UI](advanced-game-ui.md) for screen routing, focus groups and stack transfers. The runnable example for these systems is [systems-fixture.tsx](../../Web/packages/preact-vacuus/systems-fixture.tsx).

## Choose an action

```tsx
import { h, useState } from '@vacuus/preact';
import { RadialMenu, StatComparison } from '@vacuus/preact/game';

function Actions({close}: {close: () => void}) {
    const [action, select] = useState('');
    return <div>
        <RadialMenu id="wheel" size={510} pointerScale={1}
            items={[
                {id:'map', label:'Map', icon:'../FieldKit/map.svg'},
                {id:'radio', label:'Radio', icon:'../FieldKit/radio.svg'},
                {id:'rest', label:'Rest', disabled:true},
                {id:'pack', label:'Pack', icon:'../FieldKit/flask.svg'},
            ]}
            onSelect={select} onCancel={close}/>
        <div>{action}</div>
        <StatComparison id="stats" rows={[
            {id:'warmth', label:'Warmth', value:52, base:42, max:100},
            {id:'weight', label:'Weight', value:6, base:8, max:20, unit:' kg', lowerIsBetter:true},
        ]}/>
    </div>;
}
```

The first item sits at twelve o'clock. Other entries follow clockwise, including disabled actions, so the angles stay stable. Give each item a unique ID. Use `initial` to highlight an enabled item on mount. The menu takes focus after layout unless `autoFocus={false}`.

| Input | Result |
| --- | --- |
| Mouse or touch | Hover a label to highlight it. Click or tap to select. In the engine the whole annular sector is active and clicking the hub cancels. |
| Left stick, D-pad or arrow keys | Right and Down step clockwise. Left and Up step counterclockwise. Navigation wraps and skips disabled entries. |
| Enter, Space or the primary face button | Select the highlighted ID through `onSelect`. The caller decides when to close. |
| Escape or controller Back | Invoke `onCancel` when supplied. |

For direct analog aiming, pass the game's current normalized vector as `stick={{x, y}}`. Screen Y grows downward. Negate Y if your axis grows upward. The center dead zone defaults to 0.25 and retains the last highlight. Use `radialIndex(count, x, y, deadZone)` to compute the same zero-based sector in game code. It returns -1 inside the dead zone. The standard VaCuus widget supplies directional repeats. Supply an analog vector yourself only if you need continuous angles.

`size` uses local pixels. For a scaled canvas pass its uniform scale as `pointerScale`. RmlUi already projects the pointer into the layout coordinate system. The scale sets a minimum four-screen-pixel center tolerance. Preview can target each button as `wheel-map`, `wheel-radio` and so on. From 2.3 the Preview facade also exposes local layout rectangles. The Basecamp `wheel.json` scenario clicks the hub to cancel after highlighting a sector. The viewport tests repeat this at 880×495, 1600×900 and 2560×1080.

`StatComparison` displays the proposed value and the signed change from `base`. Only the bar clamps to the range between `min` (default 0) and `max`. The colored part spans the difference. Set `lowerIsBetter` for costs or elapsed times. A malformed range displays an em dash. Each row has an ID such as `stats-warmth` and gains `vc-gain` or `vc-loss` when the displayed change is nonzero.

## Pack a grid and equip an item

Use `GridInventory` for items that occupy multiple squares. Keep placements in the parent and apply the next array in `onChange`. The simpler `InventoryGrid` and `InventorySlots` continue to handle tiles and stack counts.

```tsx
import { GridInventory, type GridPlacement } from '@vacuus/preact/game';

function Pack() {
    const [places, move] = useState<GridPlacement[]>([
        {id:'vest', x:0, y:0}, {id:'coat', slot:'body'},
    ]);
    const [error, report] = useState('');
    return <div>
        <GridInventory id="bag" columns={5} rows={3} cellSize={58}
            slots={[{id:'body', label:'Body'}]}
            items={[
                {id:'vest', label:'Vest', slot:'body', shape:[[0,0],[0,1],[1,1]],
                    stats:[{id:'warmth', label:'Warmth', value:52, max:100}]},
                {id:'coat', label:'Coat', slot:'body', shape:[[0,0],[1,0]],
                    stats:[{id:'warmth', label:'Warmth', value:42, max:100}]},
            ]}
            placements={places} onReject={report}
            onChange={next => { move(next); report(''); }}/>
        <div role="status">{error}</div>
    </div>;
}
```

Each item ID identifies one instance. Describe its occupied squares with distinct integer `[x,y]` pairs. A shape may have gaps, holes or an empty upper-left corner. A placement anchors the normalized bounding box at a zero-based column and row. Rotation is clockwise in degrees, one of 0, 90, 180 or 270. A slot placement instead names an equipment slot matching the item's `slot`.

1. Drag any occupied square, or activate a square with a click or Enter and then choose a destination. Arrow keys move focus. The preview highlights the proposed footprint and flags collisions.
2. Press R or use **Rotate** while holding an item. The grabbed square stays under the cursor. Escape, Back or **Cancel** clears the selection.
3. Pick an equippable item to compare its proposed stats with the equipped item. Drop it on the slot to equip. An occupied slot returns its old item to the incoming item's original grid position. Both items must fit. Activate the equipment slot first to move the equipped item back into the grid.

`onChange(placements, destination)` runs after a valid move. Use `onCompare(candidate, equipped)` to drive a custom detail view. Use `emptyLabel`, `rotateLabel` and `cancelLabel` to localize the controls. The grid renders every square. Size it for an equipment panel and use a virtual grid for a large catalog.

For game-side validation, call `placeItem({columns, rows, items, slots, placements}, destination)`. It can add a previously unplaced item or move an existing one. On success it returns `{ok:true, placements}` without changing the source. Failures return `{ok:false, reason}`. Reasons include `duplicate`, `missing`, `shape`, `bounds`, `occupied` and `slot`. The component also reports `stale` when the held item disappears or its shape or position changes. Supply a valid initial layout. The component throws on inconsistent data to avoid displaying an ambiguous board.

`rotateShape(shape, rotation)` returns normalized cells in the original order, or an empty array for invalid input. `compareItems(candidate, equipped)` pairs the candidate's stats by ID and uses zero for missing baselines. Pass the result directly to `StatComparison`.

## Write interactive text

```tsx
import { RichText } from '@vacuus/preact/game';

<RichText id="note" text={[
    'Bring ', {icon:'../FieldKit/crystal.svg', alt:'a crystal'}, ' to ',
    {text:'Basecamp', link:'camp', tooltip:'Open the camp map'},
    {text:' before dusk', tone:'warning', effect:'wave'},
]} onLink={id => vacuus.emit('openMap', {id})}/>
```

A standalone SVG uses its `alt` in the accessible sentence and occupies one typewriter tick. To prefix visible text with an icon, supply `icon` and `text`. Links deliver opaque action IDs. The game decides what they mean. A tooltip opens on hover or focus and dismisses on blur, pointer exit or Escape. Give the component an ID to address an interactive run by source index, for example `note-run-3`.

Text and tooltips are literal text nodes, including markup and double braces. Use trusted asset paths. The `wave` and `pulse` effects animate whole grapheme clusters, including joined emoji. The first run owns a cluster that spans style boundaries. Use effects on short phrases. Each animated cluster adds an element. `PlayerUI` with reduced motion renders ordinary text. The typewriter supports the same visuals and keeps its reveal surface passive. Put actionable links in `RichText`.

## Branch a conversation

```tsx
import { BranchingDialogue } from '@vacuus/preact/game';

<BranchingDialogue id="radio" start="offer" showHistory historyLimit={20}
    nodes={{
        offer:{
            speaker:'Mira', portrait:'../FieldKit/radio.svg', voice:'offer.01',
            text:'Coming back?',
            choices:[
                {id:'yes', label:'Yes', next:'return'},
                {id:'repeat', label:'Say that again', next:'offer'},
                {id:'stay', label:'Stay here'},
            ],
        },
        return:{speaker:'Ken', text:'On my way', voice:'reply.01'},
    }}
    onVoiceStart={(cue, line) => vacuus.emit('playVoice', {cue, line})}
    onVoiceStop={(cue, line) => vacuus.emit('stopVoice', {cue, line})}
    onEnd={history => vacuus.emit('radioDone', {count:history.length})}/>
```

A line with choices follows the selected choice's `next`. A line without choices follows its own `next`. Omit the destination to end. Every visit starts a fresh reveal, including a loop to the same node. Use unique choice IDs and existing node names. Disabled replies cannot advance. The first press during reveal finishes the text. Then Enter advances or selects an enabled reply. `autoFocus` defaults to true. Use `speed`, `instant`, `skip`, `confirm`, `skipLabel` and `nextLabel` as on `Dialogue`.

Voice callbacks identify the cue and node. The game owns playback. Leaving the node or unmounting stops the cue. Revealing the rest of the text leaves playback running. `onHistory` receives completed entries in visit order with `id`, `speaker`, `text` and optional `choice` and `reply`. The default limit is 50. Set it to zero to discard the log. `showHistory` adds a scrollable transcript. Change the Preact key to replay a finished conversation.

## Coordinate animation tracks

```tsx
import { Timeline, Spring } from '@vacuus/preact/game';

function Panel({closing, cancelled}: {closing:boolean; cancelled:boolean}) {
    return <Timeline from={0} initialValues={{y:40}} reverse={closing}
        interrupt={cancelled} steps={[
            {id:'enter', parallel:[
                {id:'opacity', channel:'value', to:1, duration:160},
                {id:'y', to:0, duration:360, easing:'spring'},
            ]},
            {id:'settle', channel:'y', to:4, duration:90},
        ]}>
        {({value, values}) => <div style={{
            opacity:String(value), transform:'translateY('+values.y+'px)',
        }}>Ready</div>}
    </Timeline>;
}

<Spring from={0} to={100} initialVelocity={50} damping={0.8}>
    {x => <div style={{left:x+'px'}}>Marker</div>}
</Spring>
```

A scalar step writes the `value` channel by default. A parallel child defaults to its own ID. Set `channel` to reuse a named value across steps. A group starts after its optional delay and finishes when every child has completed its own delay and duration. Times are milliseconds. Give each child a distinct channel. `onStep` reports top-level entries, including a group as one entry.

Toggle `reverse` to retrace the same values from the current frame. An initially reversed sequence starts at its end. `paused` holds the pose for later resumption. `skip` and reduced motion jump to the directional endpoint. `onComplete` fires on arrival. `interrupt` freezes an unfinished run and calls `onInterrupt(sample)` once. Removing or replacing an unfinished sequence also interrupts it. Change the key or the sequence to start again. A new run can use the interrupted sample's `values` as its `initialValues`.

Use `easing:'spring'` for a reversible overshoot of fixed duration. For a continuously changing target choose `Spring`. Its `initialVelocity` uses units per second and applies at mount. Pausing preserves velocity and excludes paused time. See [game components](game-components.md) for frequency, damping and rest callbacks.

## Run the checks

After installing the Web dependencies, run the package suite from the plugin root.

```sh
npm --prefix Web/packages/preact-vacuus test
```

When [Preview](preview.md) is available in `Intermediate/Preview`, the suite bundles only its test fixture into a temporary directory. It drives the wheel, moves and equips a shaped item, opens a tooltip, follows a link, checks a voice transition and reverses a grouped animation. The test skips this scenario when the executable is absent.
