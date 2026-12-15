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

## Supported syntax

| Property | Values and behavior |
| --- | --- |
| `display` | `grid` or `inline-grid`. Give an inline grid an explicit width for predictable fractional tracks. |
| `grid-template-columns`, `grid-template-rows` | Space-separated lengths, percentages, `calc()`, `auto`, positive `fr` shares, and `minmax(80px, 1fr)`. The upper bound of `minmax` can be a fraction or `auto`. |
| `repeat()` in a template | `repeat(3, 40px 1fr)` repeats a list. For `auto-fit` or `auto-fill`, use one repeated track with a positive definite minimum as the entire template. Empty tracks collapse with `auto-fit` and remain with `auto-fill`. |
| `grid-auto-columns`, `grid-auto-rows` | A list of track sizes that cycles for implicit tracks. Omit `repeat()` here. |
| `grid-auto-flow` | `row` (default), `column`, `row dense`, `column dense`, `dense`. Dense placement can fill gaps before earlier items. |
| `grid-column`, `grid-row` | `auto`, `2`, `span 2`, `1 / 3`, `2 / span 2`, `1 / -1`. Lines count from 1. Negative numbers count from the end of the explicit template. Pinned items reserve cells first. |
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
}
```

Use `calc()` on width and height, minimum and maximum sizes, margins, padding, offsets (`top`, `right`, `bottom`, `left`), gaps, grid track sizes and `flex-basis`. The same expression works in a grid item and an ordinary block. Percentages resolve against the property's usual layout basis, including the item's grid area. Changing the parent size recomputes the result.

Use spaces around binary `+` and `-`. Multiply lengths by numbers and divide by nonzero numbers. Parentheses, nested `calc()` and `var()` substitutions are supported. Expressions such as `calc(2px * 3px)`, `calc(100% / 0)` and `calc(20px + 3)` are invalid. Use `0px` for a zero length inside an expression.

## Limits

This is a subset of browser layout. Use element children and numeric lines. Named areas, named lines, subgrid, masonry, `grid` and `grid-template` shorthands, separate start/end properties, and intrinsic keywords such as `min-content` are outside the subset. Use a fixed minimum with `minmax()` when content must stay readable. Track distribution uses the available space and simple content measurements. It does not implement every browser intrinsic sizing rule or track alignment mode.

A template expands to at most 1,024 tracks. Use fractional weights between 0.000001 and 1,000,000. Arithmetic nesting is limited to 32 levels. Keep `calc()` out of font sizes, transforms, colors and animation values. See the [property matrix](rcss-matrix.md) for the parser chain of each property.
