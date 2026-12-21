# Native Unreal materials in RCSS

A style key connects an Unreal **User Interface** material to your document. Use the same graph for a health bar on a HUD and a smaller one on an inventory card. The game controls which assets and parameters the document can use.

> **Version guide** — VaCuus 2.4.1 includes `shader` and `material-box`. Material Lab, material filters, static keys, script controls and the Preview catalog require the [source branch](https://github.com/ufna/VaCuus/tree/master) and its matching CLI.

## See the effect

In a development game, run **`vacuus.Feature lab`**. Choose Liquid, set Power to 35% and switch tints. Both the large gauge and its thumbnail update. Turn on Prism to tint the whole group. Run **`vacuus.Feature prism`** to compare a filtered group with a lens over the world.

[Watch the Unreal capture](https://vacuus.ufna.dev/#materials) or [open Material Lab](material-lab.md) for all six examples and the sample asset generator for earlier engine versions.

## Choose where to draw

| Goal | RCSS declaration | Input |
| --- | --- | --- |
| Fill one element | `decorator: shader(hud-shield);` | A rectangle with UV coordinates |
| Resize a frame | `decorator: material-box(frame, 48dp, 0.5, border);` | Nine slices with fixed corners and an open centre |
| Process a group | `filter: material(lab-prism);` | The element and its children, including text |
| Process the live world | `backdrop-filter: material(lab-prism);` | The scene under the Slate panel |

For individual slices and gradients, see [nine-slice sizing](ui-recipes.md#keep-a-material-s-corners-at-the-same-size). For textures captured from the world, see [3D items](scene-integration.md).

## Connect a shield

1. Set the material domain to **User Interface**. Add a scalar parameter called `Power` to the graph and use it to drive the strength of the shield. The included `M_Lab_Shield` is a working example.
2. In a **VaCuus Style Set**, add the material under `hud-shield`. Add a **Material Controls** entry with the same key and expose `Power` in **Scalars**. Call **Register Style Set** on the VaCuus subsystem before loading the document.
3. Give the element a size and apply the brush.

```css
#shield {
    width: 168dp;
    height: 168dp;
    decorator: shader(hud-shield);
}
```

Set the charge from JavaScript or [bind a model field](material-controls.md) with the TypeScript helper.

```js
vacuus.setMaterialScalar('hud-shield', 'Power', 0.85);
```

A key shares its dynamic material instance across elements. Register independent keys for independently charged shields. The catalog describes the **authored defaults**. Use your gameplay model to read the current charge. Only the game instance that registered the key can write through the bridge.

## Author a filter

Start with an identity filter. Connect **Vertex Color RGB** directly to **Final Color** and set **Opacity** to 1. In a material filter, the pixel shader receives straight linear RGB and coverage in alpha. The renderer reapplies the original coverage. Multiplying opacity by the input alpha again would thin text and translucent edges. The backdrop has full input coverage.

To tint highlights, multiply RGB by a linear colour and interpolate between the original and tinted RGB with a scalar. Combine filters in the order you want them applied.

```css
#transmission { filter: blur(2px) material(lab-prism); }
#visor { backdrop-filter: material(lab-prism) blur(3px); }
```

The graph reads the pixel at the current position. It cannot sample neighbouring pixels of the captured layer through Vertex Color. Use `blur` for spatial smoothing. Place the scene lens on a top-level Slate panel. The backdrop pass sees the scene before the VaCuus overlay. Use an element filter to include other controls.

## Keep the cost predictable

- Use a decorator when only the brush needs the effect. A group filter needs offscreen targets and additional draws. A scene filter runs at composite time even when the document is idle.
- Materials are animated by default. For an immutable brush such as a frame, add its key to **Static Materials**. The unchanged view can then reuse its render target. Leave any key using Time, changing textures or game parameters dynamic. Registration rejects static keys with writable controls.
- Keep a cooked reference to the style set. If you load by path alone, include those assets in the cook. See [sample packaging](material-lab.md#generate-the-samples). Use UI-domain materials without virtual texture sampling.

## Give the agent the actual keys

With the development agent running, request `vacuus_materials` over MCP or [export materials.json](material-controls.md#export-for-an-agent) from the game. Keep the file at the [Preview](preview.md) root. Check the key, type and default before writing a binding. Preview approximates known effects with local presets. Confirm the graph, colour, blend and scene interaction in Unreal.
