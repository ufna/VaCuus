# Keep your place while editing a running UI

> **Requires VaCuus 2.1 or later.** Use the matching version of Preview. For examples and build tools, use the [release source](https://github.com/ufna/VaCuus/tree/v2.4.1) with Git LFS enabled.

Open the Unreal console during Play in Editor and enter `vacuus.LiveReload.PreserveState 1`. Change a file in a watched `Content/DevUI` directory and save. Try typing a draft, scrolling down a list, then editing the list's stylesheet. The edited view should keep the draft, focused element and scroll position.

A save that changes only `.rcss` or `.css` replaces the stylesheet on each live file document. The document tree, JavaScript globals and running timers stay in place. RmlUi reads the source through a temporary document to rebuild its stylesheet. A batch that also changes markup or JavaScript runs the full reload described below.

The setting defaults to `0`. Use `vacuus.ReloadUI` for a clean reload while the setting is on. Set it back to `0` to make future saves start clean.

## Give local state stable IDs

```html
<input id="search" type="text"/>
<input id="show-equipped" type="checkbox"/>
<div id="items" style="display:block; height:220px; overflow:auto;">
    <!-- Inventory rows -->
</div>
<input id="access-code" type="text" vacuus-reload-reset="true"/>
```

- Use a unique, case-sensitive `id` in both versions. Reordering elements is fine. Missing or duplicate IDs and changes to the tag, input type or name skip the transfer. Give each scroller its own ID. Nonzero offsets clamp to the new layout. Focus returns to a matching visible element.
- The watcher keeps values for plain text inputs, textareas and ranges, the checked state of checkboxes, and a select's value when a single enabled option still matches. Radio groups, active compositions, text selections and pointer captures start fresh.
- Password fields, disabled or read-only subtrees and fields marked with sensitive autocomplete hints are excluded. Use `vacuus-reload-reset="true"` on any field or subtree that contains private values or should adopt new defaults. Treat the attribute as a presence flag. Keep secrets out of element IDs, too.
- Model bindings such as `data-value` retain ownership of their values. For Preact-controlled inputs, use the component hook below and exclude the native field from restoration if it would otherwise compete with the component. RmlUi can fire normal change, scroll and focus handlers during restoration. Keep irreversible game actions behind an explicit confirmation.

When RML, JS or MJS changes, the watcher gives file-backed views a freshly parsed document and a fresh script context. Rebuild JSX or TypeScript into its watched output first. The handoff applies to a single live document with a matching file URL, including a normal `<head>` section. It runs after synchronous component mounting for native controls. Nodes created by a later timer need their own state handling. Memory documents, navigation to another file and packaged games skip this handoff.

## Opt in from Preact

Create one provider at module scope in the entry bundle. Pass a schema version. The returned hook accepts a stable, unique state key followed by a normal `useState` initializer.

```jsx
import { h, render, createReloadState } from '@vacuus/preact';

const useReloadState = createReloadState('inventory-v1');

function Inventory() {
    const [page, setPage] = useReloadState('inventory.page', 1);
    return <button id="next" onClick={() => setPage(n => n + 1)}>
        Page {page}
    </button>;
}

render(<Inventory />, document.getElementById('mount'));
```

Mount into an empty element with `id="mount"`. Click twice, rebuild the bundle and check that the new script displays page 3. Each view saves only the latest committed values of mounted hooks. Use a distinct key per item and keep it stable for that component's lifetime. Change the version to discard incompatible state. In a packaged game the hook uses ordinary Preact state.

## Opt in from plain JavaScript

A view can use either the Preact provider or one application callback. The native host calls `vacuus.saveReloadState` before `onUnload` and makes the decoded value available in `vacuus.reloadState` before the first new script runs.

```js
const saved = vacuus.reloadState;
let page = saved?.version === 1 && Number.isInteger(saved.page) && saved.page > 0
    ? saved.page : 1;

if (vacuus.saveReloadState !== undefined) {
    vacuus.saveReloadState = () => ({ version: 1, page });
}
```

Return small, synchronous JSON data. The limit is 64 KiB of UTF-8 per view. The hook chooses its own data, so never return passwords, tokens or a form dump. Functions, DOM handles, timers, promises and module globals cannot migrate. Validate saved data before using it. A missing hook, thrown exception, cycle or oversized return leaves the new script with initial state.

A file rejected by the loader leaves the original document running and skips the save callback. If the replacement loads but script initialization fails, fix the script and save again. VaCuus retains the last valid script snapshot in memory for that view until a clean boot, normal close or removal. Script errors can leave a partially mounted document. Native fields absent from that document cannot be recovered on the next edit.

## Profile a running game

Use the console in the editor or a Development build. The profiler defaults to off and is compiled out of Shipping and Test builds.

| Command | Effect |
| --- | --- |
| `vacuus.Profile 1` | Show a per-view summary on screen and in the Unreal Output Log about once a second. |
| `vacuus.Profile.View 3` | Restrict sampling to view 3. Use `0` for all views. |
| `vacuus.Profile 2` | Compare element layout and paint on published frames. Show the top row on screen and up to eight rows in the log. |
| `vacuus.Profile.Row 16` | Inspect rows starting at DOM index 16. Use `-1` for automatic ranking. |
| `vacuus.Profile 0` | Stop sampling. The last on-screen messages expire shortly. |

Start with mode 1. **Host** measures average and peak UI-thread time for one view's frame call, including layout, snapshots, recording and submission when they run. Sleep and panel deferral also count as calls. **JS callbacks** measures that view's timer and animation-frame phase separately. It excludes shared promise jobs, script startup and garbage collection. Neither figure measures GPU time.

**Published** counts new command buffers. **Withheld** counts recorded frames the idle gate skipped. **Sleep** counts skipped static frames. **Deferred** counts calls with no recorded or sleeping frame, for example a rate-limited panel. Draw and command counts describe the last published buffer. An unchanged view can retain nonzero draw counts for many intervals with zero publishes.

If a view keeps publishing, switch to mode 2. Compare the observed input, model, document, resize, visibility and script commands with the elements that changed. Look for scrolling, moving boxes, focus changes or animated colors and opacity. The labels show activity and measured differences. They cannot isolate every recorder decision, such as a texture upload or forced replay for a live material. A dash means no tracked signal was observed.

The detailed walk compares up to 4,096 DOM nodes in tree order by position and tag/ID label. An insertion can move later rows. The log shows border-box coordinates and dimensions in view pixels, layout box counts, child and attribute counts, scroll offsets, opacity, focus and changed samples. Base object bytes are a lower bound using the number of visited nodes times the size of an RmlUi element. They exclude dynamic allocations and GPU meshes. Resident texture bytes are process-wide. The allocated figure can be zero without RHI accounting. Mode 2 adds inspection work outside the host timer. Return to mode 1 for timing comparisons.
