# Shadows, masks and element blur

Use a shadow on the card and apply a mask to the content inside it. Keeping
the mask on the child leaves the card's shadow intact.

```html
<div class="card">
  <div class="fade">Incoming transmission</div>
</div>
```

```css
.card {
  display: block;
  width: 280px;
  padding: 18px;
  background-color: #203050;
  border-radius: 12px;
  box-shadow: 0px 6px 12px 1px #00000066, inset 0px 2px 3px #FFFFFF30;
}
.fade {
  display: block;
  mask-image: linear-gradient(to right, #FFFFFF, #FFFFFF00);
}
```

## Choosing the effect

| Desired result | RCSS | What gets drawn |
|---|---|---|
| Shadow with a sharp edge | `box-shadow: 12px 0px 0px #00000080` | Offset silhouette outside the border |
| Soft inner edge | `box-shadow: inset 2px 2px 8px #00000088` | Shadow clipped to the padding box |
| Fade an element and its children | `mask-image: linear-gradient(to right, #FFFFFF, #FFFFFF00)` | Opacity follows the mask's alpha |
| Soften an entire subtree | `filter: blur(4px)` | Gaussian blur of the element's own pixels |
| Apply a UI material to a group | `filter: material(lab-prism)` | The element and all its descendants as a single texture |
| Apply a UI material to the scene | `backdrop-filter: material(lab-prism)` | The live scene inside a Slate panel |
| Frosted glass in Slate | `backdrop-filter: blur(4px)` | The live scene behind the panel |

See [Native Unreal materials](native-materials.md) for registration, filter order and how to read the input pixels.

A mask uses decorator syntax. Opaque black and white both pass the full image.
Use an alpha ramp for a fade. Nested masks multiply alpha, so two half-opacity
masks leave one quarter of the content visible. A mask changes pixels only.
Input still uses the element's layout and clipping rules.

A shadow takes horizontal offset and vertical offset, followed by optional
blur radius and spread. RmlUi draws the background, border and shadows into
one cached texture. Keep room for the shadow inside the view. RmlUi clamps
the capture dimensions to the viewport, so a shadow larger than the view
can be clipped. RmlUi rejects `box-shadow` in transitions and keyframes.
Animate a wrapper's opacity or transform to move or fade the whole card.

## Cost and limits

- Within a view, unchanged shadows reuse textures across published frames. A new shadow
  still gets captured when Slate skips the frame that generated it.
- A masked subtree temporarily needs two view-sized colour targets, one for
  content and one for the mask. Each BGRA8 target uses about 7.9 MiB at 1080p.
  Nesting increases peak use. Siblings can reuse targets during replay.
  `vacuus.ViewSampleCount` adds multisample storage to these layers as well.
- Element blur uses a horizontal scratch target and a vertical composite.
  The length in `blur()` is Gaussian sigma in resolved pixels. A shadow uses
  half its blur radius as sigma. The sampling interval increases for sigma
  above 16 pixels to bound GPU work, so very large values are approximate.
- Static masks allow the view to go idle. A material mask can vary with time
  and follows the same republish policy as a material decorator.

`VaCuus.Render.LayerCapture.ShadowsAndMasks` checks resource reuse, nesting and
idle behaviour. Run it on a GPU to include the 1× and 4× pixel probes. NullRHI
only checks the recorded commands and publication sequence.
