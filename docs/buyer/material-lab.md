# Material Lab

Open the console in a development game and run `vacuus.Feature lab`. The Northbound demo cycles through six animated Unreal **User Interface** materials. Each five-second shot sweeps through a low and high power setting and blends two tints. The large preview and its thumbnail share one material key.

On UE 5.6–5.8 or if the log says `Material Lab: missing`, [generate the samples](#generate-the-samples) in your engine version first.

- Choose a card or press **1–6** to hold a sample. Drag **Power** or choose a tint to take control. **Stop Tour** freezes the controls while the material keeps animating. **Start Tour** resumes from the current values.
- Use **Tab** to focus a control, **Enter** or **Space** to press a button and the arrow keys to change the slider.
- Toggle **Prism Filter** to color the complete sample, including the compass image in Legendary Loot. Run `vacuus.Feature prism` for the separate filter scene.

## Use a sample in your UI

| Key | Material | Power controls |
| --- | --- | --- |
| `lab-plasma` | `M_Lab_Plasma` | Brightness of six magnetic filaments |
| `lab-holo` | `M_Lab_Holo` | Intensity of the inventory hologram |
| `lab-frost` | `M_Lab_Frost` | Ice coverage around the edges |
| `lab-shield` | `M_Lab_Shield` | Strength of the impact wave |
| `lab-loot` | `M_Lab_Loot` | Light on the item frame and sparks |
| `lab-liquid` | `M_Lab_Liquid` | Liquid level in the cell |
| `lab-prism` | `M_Lab_Prism` | Spectral tint applied to the captured layer |

The demo registers these keys for its own views. In your game [register a Style Set](material-controls.md#register-a-key) before opening the document. For example, assign `M_Lab_Liquid` to `hud-battery` and expose its scalar `Power` and vector `Tint`. Keep animated materials dynamic. Give independent gauges distinct keys.

```css
#battery {
    width: 144px;
    height: 144px;
    decorator: shader(hud-battery);
}
```

```js
vacuus.setMaterialScalar('hud-battery', 'Power', 0.35);
vacuus.setMaterialVector('hud-battery', 'Tint', 0.03, 0.86, 1, 1);
```

The samples expect `Power` from 0 to 1 and `Tint` in linear RGBA. Prism uses `filter: material(lab-prism)` on a group. Its graph reads the captured RGB from Vertex Color and returns opacity 1. VaCuus preserves the layer's original coverage.

## Generate the samples

The repository's sample assets were saved in Unreal Engine 5.9. **The UE 5.6–5.8 GitHub archives include the source for the graphs.** Generate them with the same version of Unreal Editor as your project. The UE 5.9 archive includes ready-made graphs. Use the oldest editor you support when sharing the assets across projects. The generator is an editor tool. Your game does not need Python at runtime.

1. Enable VaCuus in a project with a writable plugin directory and build its editor target. Close the editor.
2. Use `Plugins/VaCuus/docs/buyer/author_material_lab.py` from the UE 5.6–5.8 ZIP or [Tools/author_material_lab.py from the release source](https://github.com/ufna/VaCuus/blob/v2.5.0/Tools/author_material_lab.py).
3. If you already have samples to replace, **move the seven `M_Lab_*.uasset` files out of the plugin's `Content/Materials` directory** and keep them as a backup outside the content tree. Preserve your edits separately. The script skips existing files.
4. Run the commandlet with absolute paths to your project and script. Use your engine's `UnrealEditor-Cmd` executable, or `UnrealEditor-Cmd.exe` on Windows.

```sh
UnrealEditor-Cmd "/path/to/MyGame.uproject" -run=pythonscript -EnablePlugins=PythonScriptPlugin -script="/path/to/Plugins/VaCuus/docs/buyer/author_material_lab.py" -unattended -nullrhi
```

Look for seven `Authored` or `Keeping` messages in the project log. Open the editor, enable **Show Plugin Content** in the Content Browser and check `/VaCuus/Materials`. Run the demo with rendering enabled to verify the compiled shaders. If your build loads the samples only by path, include them in the cook. For the entire library add this entry to the project's `Config/DefaultGame.ini`.

```ini
[/Script/UnrealEd.ProjectPackagingSettings]
+DirectoriesToAlwaysCook=(Path="/VaCuus/Materials")
```

## Check the controls from the command line

Install [Preview](preview.md) 2.5.0 and run from the plugin root. The [scenario](../../Content/DevUI/MaterialLab/check.json) waits for the automatic color transition, stops and starts the tour from the keyboard, changes cards rapidly, adjusts the gauge and toggles Prism three times.

```sh
Intermediate/Preview/vacuus preview Content/DevUI/MaterialLab/lab.rml \
  --size 1600x900 --scenario Content/DevUI/MaterialLab/check.json \
  --strict --layout --a11y --stable power-value --stable deck \
  --out Saved/Preview/material-lab.png
```

Try `--size 720x1280` for the portrait layout. The final image should show **Legendary Loot** with the Polar swatch, **71%** power and Prism on. The JSON report records the parameters in `materialPreview`. Preview uses local shader approximations. Verify final color, blending and GPU cost in Unreal.
