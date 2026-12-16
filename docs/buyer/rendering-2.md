# Rounded shapes and CSS compatibility

Use a square element with `border-radius: 50%` for a disk. Give it a border and a transparent background for a hollow ring. The outer and inner edges are antialiased at the default sample count in both Unreal and Preview.

## A ready-to-run example

Save these two files together under `Content/DevUI`.

**rings.rml**

```xml
<rml>
<head>
    <link rel="stylesheet" href="rings.css"/>
</head>
<body>
    <div class="disk"/>
    <div class="ring"/>
    <div class="pill"/>
</body>
</rml>
```

**rings.css**

```css
body {
    display: flex;
    width: 100%;
    height: 100%;
    align-items: center;
    place-content: center;
    gap: 16dp;
    background-color: #121b2c;
}
div {
    box-sizing: border-box;
    width: 64dp;
    height: 64dp;
    border-radius: 50%;
}
.disk { background-color: #8de4ff; }
.ring { border: 3dp solid #ffbd52; }
.pill {
    width: 128dp;
    border: 2dp solid #adf9ce;
    background-color: #224333;
}
```

From the plugin root, with the [Preview CLI](preview.md) on your path, run

```sh
vacuus preview Content/DevUI/rings.rml --size 384x128 --out rings.png --strict
```

## What the renderer draws

For a single rounded box with a solid background, a uniform border, or both, the renderer submits one quad. The pixel shader computes the distance and local normal at each edge, projects the screen pixel onto that normal and integrates coverage against the tangent. The border covers the difference between the two disks or rounded rectangles. The premultiplied fill and stroke share that boundary, so their colors meet without overlapping or leaving a transparent seam. Very small radii can still differ from an exact curved-area integral.

The same technique draws the background and border of a cached box shadow. Square corners keep the existing geometry path and allocate no rounded-box shader. Existing pixel and `dp` radii work without a content change. A circular frame now measures its radius at the outside of its border.

Different widths or colors on individual edges, fragmented inline boxes and backends without the rounded-box shader use the original tessellated mesh. Clip masks, image and gradient decorators, and arbitrary transformed meshes retain their existing edge treatment. For polygon edges in Unreal, [per-view MSAA](perf-guide.md) is still available through `vacuus.ViewSampleCount`. Its default remains 1.

## Stylesheet behavior

- `.css` and `.rcss` share the [RCSS parser and property set](rcss-matrix.md). The editor watches both extensions. Loose DevUI staging and the packed bundle include both. The plugin's shared styles remain available when demo documents are excluded.
- `<link rel="stylesheet" href="theme.css"/>` works without a MIME type. Existing `type="text/css"` and `type="text/rcss"` links keep working. RML uses a self-closing link tag.
- Each corner has a single circular radius. Percentages use the shorter side of the border box, so a wide element at 50% becomes a capsule. A mixed value such as `calc(50% - 1dp)` follows the box as it resizes. The slash syntax for elliptical corners is unsupported.
- `border` and the four edge shorthands take a width and color in either order. The `solid` keyword is optional. With an explicit `solid` and no width, the default is 3px. A bare color retains the existing RCSS width. Use `border: none` to set the width to zero. Dashed and dotted strokes are unsupported.
- For flex layouts, `place-content` expands to `align-content` followed by `justify-content`. A single shared value applies to both. Use `start` and `end` as aliases for `flex-start` and `flex-end`. For cross-axis item placement on one line, use `align-items`.

## How to verify

`Tools/Preview/tests/analytic.rs` checks the alpha of every pixel against a 32 × 32 subpixel reference for a 64px disk, a 3px ring and a filled frame. It also compares CSS with legacy RCSS and checks a corner whose radius extends past the midpoint. The sharp rectangle is the control.

The Unreal automation tests `VaCuus.Render.RoundedBox.Recording` and `VaCuus.Render.RoundedBox.CoverageGPU` check command counts and a single-sample GPU readback respectively. Run the latter with a real RHI. The recording test also checks that a second identical frame publishes no resources.
