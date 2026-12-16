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

## Supported syntax

| Property | Values and behavior |
| --- | --- |
| `display` | `grid` or `inline-grid`. Give an inline grid an explicit width for predictable fractional tracks. |
| `grid-template-columns`, `grid-template-rows` | Space-separated lengths, percentages, `calc()`, `auto`, positive `fr` shares, and `minmax(80px, 1fr)`. The upper bound of `minmax` can be a fraction or `auto`. |
| `repeat()` in a template | `repeat(3, 40px 1fr)` repeats a list. For `auto-fit` or `auto-fill`, use one repeated track with a positive definite minimum as the entire template. Empty tracks collapse with `auto-fit` and remain with `auto-fill`. |
| `grid-template-areas` | `none` or quoted rows. The matrix can add explicit tracks beyond the size lists. Their sizes come from the auto-track lists. |
| `grid-template`, `grid` | `none`, `rows / columns` or quoted areas with optional row sizes and column list. Missing row sizes default to `auto`. The `grid` shorthand also resets auto tracks and flow. |
| `grid-area` | One name or up to four edges in `row-start / column-start / row-end / column-end` order. For example, `2 / 2 / span 2 / 4`. |
| `grid-auto-columns`, `grid-auto-rows` | A list of track sizes that cycles for implicit tracks. Omit `repeat()` here. |
| `grid-auto-flow` | `row` (default), `column`, `row dense`, `column dense`, `dense`. Dense placement can fill gaps before earlier items. |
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

## Inspect the cascade

Add `--styles` to a [Preview capture](preview.md). For each element the JSON report lists the winning properties in name order. The `value` field includes variable substitutions in ordinary declarations. The report keeps `specified` when the authored expression differs, and leaves custom properties such as `--edge` unexpanded.

* `origin` identifies a stylesheet rule or an inline value. Script assignments also count as inline.
* `source`, `line` and `selector` identify the winning rule when RmlUi has that information. The line points to the rule, which may contain several declarations.
* `inherited` and, for ancestors with an ID, `inheritedFrom` distinguish inherited values from declarations on the element.
* `computed` gives the resolved font size, line height, letter spacing, foreground or background color, and visible width or height when declared. Sizes follow `box-sizing`. The outer element rectangle in the report always includes the border.

Grid row and column declarations now expand to start and end properties. Use those individual names for property reads and overrides. For example, `grid-row: 2 / 4` followed by `grid-row-start: 1` keeps the end at 4.

## Limits

Use element children. Choose simple ASCII identifiers such as `side_panel` or `map-view`. Use unique line names outside `repeat()`. Unknown names fall back to automatic placement. Subgrid, masonry, intrinsic keywords such as `min-content`, named spans and the `auto-flow` forms of the `grid` shorthand are outside this subset. Use `grid-auto-flow` separately. Track distribution uses the available space and simple content measurements, so intrinsic sizes can differ from a browser's.

A template expands to at most 1,024 tracks per axis. Use fractional weights between 0.000001 and 1,000,000. Arithmetic nesting is limited to 32 levels. Keep `calc()` out of transform functions, colors and animation values. See the [property matrix](rcss-matrix.md) for the parser chain of each property.
