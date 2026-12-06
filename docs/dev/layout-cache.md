# Layout boundary (patch #25)

Before the patch, any layout change anywhere in a document re-formatted the whole document from its root. A screen with
a long list behind a small, live dialog paid the list's full layout on every change in the dialog. Patch #25
(`VENDORED_TAG.txt`) adds `layout-boundary: on`: a change inside such an element lays out that element alone.

## Finding

Measured 2026-12-06, Zvt03 Controls screen: binding edit dialog over a Controls list of a few hundred
rows, one slider dragged. Unreal Insights, VaCuusUI thread, per UI frame:

| | Dragging | Idle |
|---|---|---|
| `VaCuus Update (UI)` | 14.0 ms | 1.2 ms |
| `Context::Update Layout` | 7.0 ms (about 14 ms per pass, every other frame) | 0.08 ms |
| `Context::Update DataModels` | 5.7 ms | 0.002 ms |
| `Context::Update Style` | 1.3 ms | 1.1 ms |
| `FormattingContext::FormatIndependent` calls | 10,141 | 122 |
| `ElementText::GenerateLine` calls | 3,770 | 45 |
| SVG parse + rasterize + `SetInnerRML` | about 0.3 ms | - |

UI frames fell from 120/s to 45-65/s. The game thread held 120 fps throughout.

DataModels is a separate cause, on the host's side: `FVaCuusBoundModel::ApplyUpdate` dirties top-level
names only (`VaCuusBoundModel.cpp:471-479`), so a model with one large top-level struct re-evaluates
every view under it. A host splits its model by update rate; that needs no engine change.

## Mechanism, unpatched

- `Element::DirtyLayout` forwarded straight to the owner document. Nothing recorded which subtree changed.
- `ElementDocument::UpdateLayout` formats the document from the root whenever it is dirty (`LayoutEngine.cpp:10-16`).
- `FormattingContext::FormatIndependent` formats every subtree every pass and keeps nothing between passes.
- So a text change in a dialog re-formatted every row of a list it overlays. Moving a slider bar does
  not: `WidgetSlider` positions its parts with `SetOffset` (`WidgetSlider.cpp:267-352`).
  `ElementSVG::SetInnerRML` does not either: it dirties the SVG only (`ElementSVG.cpp:90-104`).
  Replacing an element's children does.

## Upstream

Vendored: 6.3, `ba95ffe8`. Upstream master on 2026-12-05 (`09cd90f3`) is 35 commits ahead; none adds
layout caching. Related, none merged:

- #582 (open PR) - cache for shrink-to-fit width: nested flex from O(N^2) to O(N), within one pass.
- #1038 (closed, unmerged) - `LayoutDetails::SizingCache` for flex measuring passes; nested flex
  containers re-format their items per measuring step, exponential in depth. The finding above
  shows 690 `FlexFormattingContext::Format` calls per frame: likely part of the 14 ms.
- #1024 (closed, unmerged) - skip hidden documents in `Context::Update`.

The first two cut the cost of one pass. Neither avoids a pass over a subtree that did not change.

## Design

The boundary is a relayout root: a change inside it formats the boundary alone, against what it was formatted against
last time, and stops there if nothing its parent reads has moved.

A cache on the unchanged subtree (the list) was the first proposal. It was dropped: it needs a mark on every large
subtree behind every live element, and misses whenever the cached subtree is formatted more than once per pass, which
flex measuring does (`FlexFormattingContext.cpp:340`, `:683`, `:956`). A root on the changing subtree needs one mark per
dialog, whatever sits behind it.

- Opt-in: `layout-boundary: off | on`, not inherited, forces layout. Turning it on or off is a full pass.
- Dirty tracking: `Element::DirtyLayout` walks up from the parent to the nearest boundary and queues it on the document.
  It starts at the parent because an element's own properties may change how its parent places it (`position`,
  `float`, margins). Child insertion and removal start at the element itself: only its content changed. No boundary on
  the way: the document is dirtied, as before. A direct `ElementDocument::DirtyLayout` (context resize) is a full pass.
- Recording: `FormattingContext::FormatIndependent`, for a boundary, stores its inputs (containing block resolved by
  `LayoutDetails::GetContainingBlock`, scrollbars already subtracted; override box; backup context) and its outputs (box,
  visible overflow, baseline), stamped with the document's full-pass generation. The last call in a pass wins; flex and
  table formatting measure first and format for real last.
- Update: a dirty document formats in full and drops the queue. Otherwise each queued boundary is formatted alone,
  with a `RootBox` holding its recorded containing block as the parent. Formatting reads only the containing block
  from the parent container. Same outputs: done, the parent's placement still holds, and descendant offsets are
  relative to the boundary. Different outputs, or a record older than the last full pass (the boundary was hidden): one
  full pass.
- `position: absolute` or `fixed` only. Anything else logs a warning once and is never recorded, so every change inside
  it is a full pass. Two reasons:
  - Its own absolute and fixed descendants climb the container chain to the nearest positioned ancestor
    (`LayoutDetails.cpp:159-165`). Past the boundary they would reach the stand-in root.
  - Out of flow, no parent asks it for a shrink-to-fit width. An in-flow boundary would need one recorded, and asking a
    flex container for it re-formats its whole subtree in a 10000px measuring root (`ContainerBox.cpp:263-270`,
    `FlexFormattingContext.cpp:95-113`). The first version did, after the real layout, and drew every flex-centred
    Nebula dialog top-left with its content at measuring widths.
- Nested boundaries: the inner one is formatted alone; if its box changed, the whole document is, not the outer
  boundary.
- Observable: `ElementDocument::GetLayoutBoundaryStats` counts full passes, boundary passes and escalations.

## Where it pays

- Nebula's `.dialog-backdrop` is the shape it was built for: `position: absolute`, pinned to all four edges, so its box
  never depends on its content and a change inside never escalates. One declaration covers every dialog.
- A content-sized boundary (absolute with auto width) escalates whenever its box changes; it still pays when the
  content changes and the box does not.
- A list or panel in flow cannot be one. Put the live content in an overlay instead.

## Tests

`VaCuus.Core.Layout.Boundary` (`Source/VaCuus/Private/Tests/VaCuusLayoutBoundaryTest.cpp`), each guarded by a restore
check:

- A change inside an edge-pinned block boundary: no full pass, one boundary pass, and the boxes inside moved.
- An edge-pinned flex boundary centring its child: centred after the first full pass and after a boundary pass.
- A change outside every boundary: one full pass.
- A change inside a content-sized boundary: one escalation, its new width.
- A change inside an in-flow boundary: warns once, escalates.
- A change inside and one outside in the same frame: one full pass.

Not covered yet: scrollbars appearing inside a boundary scroll box, `data-for` rows inside, font load and DPI change,
nested boundaries.

## Measuring

`bRmlInsightsZones = true` in `VaCuusRml.Build.cs` (patch #26, off by default) turns RmlUi's `RMLUI_Zone*` markers
into Insights CPU scopes (`Include/RmlUi/Core/Profiling.h`). `Context::Update` carries one zone per phase,
`SVGCache` one for parse and one for rasterize. A full pass shows as `ElementDocument::UpdateLayout`, a boundary-only
one as `ElementDocument::UpdateLayout Boundaries`. `stat namedevents` adds the `VaCuus * (UI)` cycle stats. Record with
`Trace.Start cpu,frame,log`.
