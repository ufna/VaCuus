# Grid and `calc()`

Use a grid for elements that share rows and columns. The container controls tracks and spacing. Put each item in its own element, including text labels. A card can contain a separate grid or flex layout.

```html
<div class="board">
  <div class="title">Inventory</div>
  <div>Map</div>
  <div>Compass</div>
  <div>Key</div>
</div>
```

```css
.board {
    --edge: 12dp;
    display: grid;
    width: calc(100% - var(--edge) * 2);
    margin-left: var(--edge);
    grid-template-columns: repeat(auto-fit, minmax(120dp, 1fr));
    grid-auto-rows: 44dp;
    gap: 8dp 12dp;
}
.title { grid-column: 1 / -1; }
```

The title spans every explicit column. Additional items fill the next row and wrap as the container narrows. A spanning item also occupies each column it crosses, so `auto-fit` keeps those columns. For a fixed number of equal columns, use `repeat(3, 1fr)`.

## Named regions

A layout can move the same elements between tracks without changing the markup. Give the grid a quoted row for each row of cells. Repeat a name to span multiple cells and use a dot for an empty cell. Each row must have the same number of cells, and each name must fill a rectangle.

```html
<div class="map">
    <div id="view"/>
    <div id="heading"/>
    <div id="rail"/>
    <div id="badge"/>
</div>
```

```css
.map {
    display: grid;
    width: 400px;
    grid-template-areas: "heading heading heading"
                         "rail    view    view"
                         "rail    view    view";
    grid-template-rows: 24px 40px 32px;
    grid-template-columns: [edge] 80px [middle] repeat(2, 1fr) [finish];
    gap: 4px 10px;
}
#heading { grid-area: heading; }
#rail    { grid-area: rail; }
#view    { grid-area: view; }
#badge   {
    grid-row: 2 / 4;
    grid-column: middle / finish;
    place-self: center start;
    width: 12px;
    height: 12px;
}
```

The view starts at (90, 28) and spans 310 × 76 pixels. The badge shares the view's cells and sits at (90, 60). The same template can be written as one declaration.

```css
.map {
    grid-template: "heading heading heading" 24px
                   "rail    view    view"    40px
                   "rail    view    view"    32px
                   / [edge] 80px [middle] repeat(2, 1fr) [finish];
}
```

## Intrinsic tracks and automatic placement

Use `min-content` for a narrow label column that may wrap and `max-content` for a value that should stay on one line. The measurements use the actual font and whitespace rules. For text that may fill a limited amount of space, `minmax(min-content, max-content)` grows from the longest unbreakable segment toward the preferred width. A column with a fixed-width child accounts for that width and its outer edges.

```css
.stats {
    display: grid;
    grid: auto-flow 28px / min-content 1fr max-content;
    gap: 4px 12px;
}
.inventory {
    display: grid;
    grid: 36px 36px / auto-flow dense 80px 120px;
    gap: 8px;
}
```

The first grid adds 28px rows as items fill its three columns. The second grid fills two rows from top to bottom and adds columns from left to right. Its implicit column widths alternate between 80px and 120px. Use `dense` only when filling an earlier gap is more important than maintaining visual order.

The `auto-flow` half of `grid` sizes implicit tracks. The other half describes the explicit template. Use `grid-auto-flow` for a separate declaration. The `grid-template` shorthand controls only explicit tracks and areas.

## Supported syntax

| Property | Values and behavior |
| --- | --- |
| `display` | `grid` or `inline-grid`. Give an inline grid an explicit width for predictable fractional tracks. |
| `grid-template-columns`, `grid-template-rows` | Space-separated lengths, percentages, `calc()`, `auto`, `min-content`, `max-content`, positive `fr` shares and `minmax(80px, 1fr)`. The upper bound of `minmax` can be a fraction, `auto` or an intrinsic keyword. |
| `repeat()` in a template | `repeat(3, 40px 1fr)` repeats a list. For `auto-fit` or `auto-fill`, use one repeated track with a positive definite minimum as the entire template. Empty tracks collapse with `auto-fit` and remain with `auto-fill`. |
| `grid-template-areas` | `none` or quoted rows. The matrix can add explicit tracks beyond the size lists. Their sizes come from the auto-track lists. |
| `grid-template`, `grid` | `none`, `rows / columns` or quoted areas with optional row sizes and column list. Missing row sizes default to `auto`. The `grid` shorthand also resets auto tracks and flow and accepts either [auto-flow form](#intrinsic-tracks-and-automatic-placement). |
| `grid-area` | One name or up to four edges in `row-start / column-start / row-end / column-end` order. For example, `2 / 2 / span 2 / 4`. |
| `grid-auto-columns`, `grid-auto-rows` | A list of track sizes that cycles for implicit tracks. Omit `repeat()` here. |
| `grid-auto-flow` | `row` (default), `column`, `row dense`, `column dense`, `dense`. Dense placement can fill gaps before earlier items. The direction may also follow `dense`. |
| `grid-column`, `grid-row` | `auto`, `2`, `span 2`, `1 / 3`, `2 / span 2`, `1 / -1`. Lines count from 1. Negative numbers count from the end of the explicit template. Pinned items reserve cells first. |
| `grid-column-start`, `grid-column-end`, `grid-row-start`, `grid-row-end` | An integer line, `auto`, `span N` or a name. Define named lines in square brackets between tracks. Named areas also expose `name-start` and `name-end` lines. |
| `place-items`, `place-self` | One shared alignment or vertical then horizontal alignment, such as `center end`. |
| `gap`, `row-gap`, `column-gap` | A single length for both axes or the row gap followed by the column gap. |
| `justify-items`, `justify-self`, `align-items`, `align-self` | `start`, `end`, `center`, `stretch`. The `-self` properties also accept `auto`. The default stretches items whose corresponding size is automatic. |

For a 400px container with `grid-template-columns: 60px 1fr 2fr` and `column-gap: 20px`, the columns are 60px, 100px and 200px wide. Fractions share the space left after fixed tracks and gaps. Give the grid a definite height to distribute unused vertical space among fractional rows. Automatic rows grow with their content.

## Calculated lengths

```css
.panel {
    width: calc((100% - 2em) / 2);
    height: calc(50% + 10dp);
    min-width: calc(8rem + 4px);
    padding-left: calc(1vw + 2dp);
    font-size: calc(125% + 2dp);
    line-height: calc(150% + 1px);
    letter-spacing: calc(0.1em - 1px);
    border-width: calc(1dp + 2px);
    border-radius: calc(1em / 2);
}
```

Use `calc()` on width and height, minimum and maximum sizes, margins, padding, offsets (`top`, `right`, `bottom`, `left`), gaps, grid track sizes and `flex-basis`. The same expression works in a grid item and an ordinary block. Percentages resolve against the property's usual layout basis, including the item's grid area. Changing the parent size recomputes the result.

In `font-size`, percentages and `em` refer to the parent font size. Percentages in `line-height` refer to the element's computed font size. Percentages in `vertical-align` refer to its line height. A calculated line height and letter spacing pass their resolved pixel values to descendants.

For `border-width` and individual border widths, `letter-spacing`, `scrollbar-margin`, `perspective` and `transform-origin-z`, use lengths only. These properties reject percentages anywhere in the expression.

For `border-radius` and individual corners, percentages resolve against the shorter side of the border box. For example, `calc(50% - 1dp)` follows the box as it resizes. See [rounded shapes and CSS compatibility](rendering-2.md).

Use spaces around binary `+` and `-`. Multiply lengths by numbers and divide by nonzero numbers. Parentheses, nested `calc()` and `var()` substitutions are supported. Expressions such as `calc(2px * 3px)`, `calc(100% / 0)` and `calc(20px + 3)` are invalid. Use `0px` for a zero length inside an expression.

## Transforms and transitions

```css
.card {
    --distance: 40px;
    --duration: 100ms;
    --tilt: 10deg;
    width: 60px;
    opacity: calc(1 - 0.25);
    transform: translateX(0px) rotate(0deg);
    transform-origin: calc(50% + 5px) 50%;
    transition: transform calc(2 * var(--duration)) ease-in-out;
}
.card.open {
    transform: translateX(calc(50% + var(--distance))) rotate(calc(var(--tilt) * 2));
}
```

Here the horizontal movement is 70px and the final angle is 20 degrees. A percentage translation uses the element's own border box. Horizontal and vertical origins also accept mixed percentages and lengths. Relative units are resolved for the current font, display scale and viewport.

| Argument | Supported calculations |
| --- | --- |
| `translateX`, `translateY`, `translate`, `translate3d` | Lengths and percentages on X and Y. Use commas between axes. One-argument `translate` moves along X. |
| `translateZ` and Z in `translate3d` | Lengths only. |
| `perspective()` function | A length reducible to one unit, such as `calc(500px * 2)`. For mixed length units use the `perspective` property. |
| Rotate and skew angles | Combine `deg`, `rad`, `grad` and `turn` inside `calc()`. |
| Scale, matrix, 3D rotation axis, opacity | Unitless arithmetic such as `calc(var(--zoom) / 2)`. |
| Transition and animation durations and delays | `s`, `ms` and time calculations such as `calc(0.1s + 50ms)`. The duration must be positive. |

Use `linear`, `ease`, `ease-in`, `ease-out` and `ease-in-out` for standard timing curves. RCSS tween families such as `cubic-in-out` and `back-out` remain available. Arbitrary `cubic-bezier()` and `steps()` curves are unsupported. Calculated length endpoints interpolate in transitions and keyframes. Percentage portions remain relative as the containing block changes.

Run `vacuus preview menu.rml --strict --styles --out menu.png` to catch rejected values and inspect the winning declarations. The diagnostics include hints for unsupported grid modes, invalid transform arguments and timing functions. With variables, inspect the substituted value as well as the original declaration.

## Inspect the cascade

Add `--styles` to a [Preview capture](preview.md). For each element the JSON report lists the winning properties in name order. The `value` field includes variable substitutions in ordinary declarations. The report keeps `specified` when the authored expression differs, and leaves custom properties such as `--edge` unexpanded.

* `origin` identifies a stylesheet rule or an inline value. Script assignments also count as inline.
* `source`, `line` and `selector` identify the winning rule when RmlUi has that information. The line points to the rule, which may contain several declarations.
* `inherited` and, for ancestors with an ID, `inheritedFrom` distinguish inherited values from declarations on the element.
* `computed` gives the resolved font size, line height, letter spacing, foreground or background color, and visible width or height when declared. Sizes follow `box-sizing`. The outer element rectangle in the report always includes the border.

Grid row and column declarations now expand to start and end properties. Use those individual names for property reads and overrides. For example, `grid-row: 2 / 4` followed by `grid-row-start: 1` keeps the end at 4.

## Limits

Use element children. Choose simple ASCII identifiers such as `side_panel` or `map-view`. Use unique line names outside `repeat()`. Unknown names fall back to automatic placement. Subgrid, masonry and named spans are unsupported. Track distribution uses the available space and RmlUi content measurements. Rows measure natural height after columns resolve. Spanning items distribute their contribution across eligible tracks. Their intrinsic sizes, percentage children and very long unbroken lines can differ from a browser layout.

A template expands to at most 1,024 tracks per axis. Use fractional weights between 0.000001 and 1,000,000. Arithmetic nesting is limited to 32 levels. Use literal colors or custom properties for colors. See the [property matrix](rcss-matrix.md) for the parser chain of each property.
