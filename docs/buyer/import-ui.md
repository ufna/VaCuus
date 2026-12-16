# Import a Widget Blueprint or Figma screen

VaCuus 2.3 provides a source migration command in the [web CLI](project-tools.md). Run it from the plugin root after installing the Web dependencies. Keep a separate output directory for each screen. Regeneration replaces files with the same names. Use `--check` to detect drift without writing.

## Widget Blueprint

1. Save a Widget Blueprint with its own designer root. In the Unreal Editor console, run `vacuus.ExportWidget /Game/UI/WBP_Menu.WBP_Menu`. Use the asset's full object path, without the generated class suffix.
2. Locate `Saved/VaCuus/Widgets/WBP_Menu.json` in your game project. Two assets with the same short name share an export filename. Move each export into its own source directory before exporting the next one.
3. Set `PROJECT` to your project directory and run the conversion.

```sh
node Web/packages/cli/bin/vacuus.mjs import-ui umg \
  "$PROJECT/Saved/VaCuus/Widgets/WBP_Menu.json" --out "$PROJECT/Content/DevUI/Menu" --json
```

The editor reads the designer tree without constructing a player widget. It exports canvas anchors, offsets, alignment, box slots, child order, text, colors, opacity, visibility, sizes and enabled states. The CLI creates layout containers and buttons. It records unresolved image paths, property bindings, animations, auto-sized pivots and unsupported widget types as warnings.

The result is a static starting screen. Connect gameplay actions and data in the target application. Blueprint event graphs, inherited roots, custom Slate rendering, localization history, font assets and exact control skins are outside the conversion. Verify positions at several sizes. Overlay alignment and content-sized slots may require different layout rules.

## Figma frames and components

Use a local [file JSON export](https://developers.figma.com/docs/rest-api/file-node-types/) and optionally [local variables](https://developers.figma.com/docs/rest-api/variables-types/). No network connection or API credentials are required by the converter. Choose a node ID from the file or pass a single node export. For a full document use `--node`. A nodes response containing `nodes[id].document` is also accepted.

```sh
node Web/packages/cli/bin/vacuus.mjs import-ui figma Menu.json --node 12:48 \
  --variables Variables.json --out "$PROJECT/Content/DevUI/Menu" --json
```

The converter handles horizontal and vertical auto layout, spacing, padding, alignment, simple solid paints, rounded corners, ellipses, text and rectangular bounds. A component or instance can be exported on its own by passing its ID. Review the warnings for vector art, image fills, gradients, effects and unsupported layers. Export the original art separately and use [asset checks](assets-and-tokens.md) to verify it. Prototype links, instance behavior and custom fonts need application code or assets.

## Design variables

```sh
node Web/packages/cli/bin/vacuus.mjs import-ui figma Variables.json --out Saved/Theme
node Web/packages/cli/bin/vacuus.mjs tokens Saved/Theme/tokens.json \
  --out "$PROJECT/Content/DevUI/Theme" --ts "$PROJECT/UI/theme.ts"
```

Colors become RGBA tokens, floats become pixel metrics, and strings scoped to font families become font tokens. Review unitless numbers before using them as lengths. The default mode of each collection supplies base values. Other modes with the same name form a shared variant. Aliases resolve against each collection's selected mode. A cycle or unknown alias stops generation. Style values on the imported screen are snapshots. Use the generated palette in your source components to switch themes.

## Hand the result to an agent

| File | How to use it |
| --- | --- |
| `screen.rml`, `screen.rcss` | Load in Preview and connect actions to stable element IDs. |
| `nodes.json` | Match each generated ID to the original name, type and source ID. Repeated names receive numeric suffixes. |
| `components.json` | Locate component and instance IDs, their source component references and variant properties. |
| `tokens.json` | Generate [theme files](assets-and-tokens.md) when variables are provided. |

Keep JSON metadata outside DevUI if you do not want the game to ship it. Check the exported text for private data. The importer accepts a maximum depth of 96 and 4,096 nodes per screen.

```sh
V=Intermediate/Preview/vacuus
"$V" preview "$PROJECT/Content/DevUI/Menu/screen.rml" \
  --root "$PROJECT/Content/DevUI" --out Saved/Menu.png --strict
```

Run [Agent QA](agent-qa.md) after adding controls and callbacks. Compare the output with the source at the target DPI, verify focus order and record a short interaction with a test account.
