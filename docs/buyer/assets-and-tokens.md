# Sprite atlases and design tokens

> **Requires VaCuus 2.1 or later.** Use the matching version of Preview. For examples and build tools, use the [release source](https://github.com/ufna/VaCuus/tree/v2.5.0) with Git LFS enabled.

Use the Web CLI to turn source art and a theme into files a VaCuus document can load. Keep the originals in your Web project. Put generated images and RCSS in the **consumer project's** `Content/DevUI` so the [shipping bundle](setup.md) picks them up.

Use Node.js 22.18 or newer. In the examples, `vacuus` means `node <plugin>/Web/packages/cli/bin/vacuus.mjs` after the [Web setup](../../Web/README.md). Packing also needs [standalone Preview](preview.md). The CLI looks for `Intermediate/Preview/vacuus` (`vacuus.exe` on Windows) under the plugin. Set `VACUUS_PREVIEW_CLI` to the absolute path of a matching Preview CLI to use a separate installation. The asset and token commands run without opening Unreal.

## Try a panel

From your project directory, put the [sample art](../../Web/packages/cli/fixtures/assets/art) in `Web/art` and the [sample theme](../../Web/packages/cli/fixtures/assets/theme.json) in `Web/theme.json`. Run these commands.

```sh
vacuus assets pack Web/art --out Content/DevUI/HUD/gen
vacuus tokens Web/theme.json --out Content/DevUI/HUD/gen --ts Web/src/tokens.ts
```

Save the following as `Content/DevUI/HUD/panel.rml`.

```html
<rml>
<head>
    <title>Field panel</title>
    <link type="text/rcss" href="gen/atlas.rcss"/>
    <link type="text/rcss" href="gen/tokens.rcss"/>
    <style>
        body { margin: 0; width: 100%; height: 100%; background-color: var(--vc-panel);
               color: var(--vc-text); font-family: var(--vc-body); font-size: 22dp; }
        #direction { position: absolute; left: var(--vc-gap); top: 16dp; width: 32dp; height: 24dp; }
        #name { position: absolute; left: 56dp; top: 14dp; color: var(--vc-accent); }
        #stop { position: absolute; left: 160dp; top: 16dp; width: 24dp; height: 24dp; }
    </style>
</head>
<body class="vc-theme-night">
    <img id="direction" sprite="atlas-nav-up" alt="Up"/>
    <div id="name">Ascent</div>
    <div id="stop" class="atlas-stop"/>
</body>
</rml>
```

Verify the references, then check the rendered document.

```sh
vacuus assets audit Content/DevUI/HUD/panel.rml --json
vacuus preview Content/DevUI/HUD/panel.rml --size 200x56 --expect direction --expect stop --strict --out panel.png
```

## Pack images

```sh
vacuus assets pack Web/art --name hud --padding 2 --max-size 2048 --out Content/DevUI/HUD/gen --json
```

The packer recursively reads static PNGs and self-contained SVGs. It sorts by height and width with a stable path order, tries different row widths and lays out one sheet without rotation. Preview renders the sheet in one pass with VaCuus's vector renderer. The packer extends each sprite's edge and corner pixels into a private border. Bilinear filtering at the sprite boundary then samples its own colors, even at a larger display size.

- `hud.png` holds the RGBA atlas. Preview uses premultiplied rendering, so invisible RGB and low-alpha colors can change on readback.
- `hud.rcss` defines a native `@spritesheet` and a sized decorator class per sprite. `nav/up.svg` becomes `hud-nav-up` for both `<img sprite="hud-nav-up"/>` and `<div class="hud-nav-up"/>`. Each source pixel is one `dp` at the default display size. The PNG path in the sheet is relative to that sheet. Keep them together.
- `hud.json` lists source paths, sprite IDs and inner `x`, `y`, `width` and `height` in pixels. The same data appears in `atlas` with `--json`. Only the PNG and RCSS are required at runtime. JSON under DevUI also ships.

The default name is `atlas`. Use a unique lowercase kebab-case name per sheet. Input paths are lowercased and runs of punctuation or separators become a dash. Collisions, broken images, fully transparent sprites and overflow fail the command. Padding defaults to two pixels per side and accepts 1–64. The maximum side defaults to 4096 pixels and can be lowered. If packing fails, split the art across named sheets or reduce source dimensions. The layout is a heuristic and can leave unused space.

Give SVGs a numeric or `px` width and height, or a `viewBox`. The result is a fixed-resolution sprite. Keep the [SVG file](vector-assets.md) for graphics that need to stay sharp across a large scale range.

## Load a one-color image as a mask

> **Only on master** since [#46](https://github.com/ufna/VaCuus/pull/46). Use the plugin, Web CLI and Preview from the same checkout. In 2.5.0 use a white RGBA image with the shape in its alpha channel and tint it with `image-color` using an ordinary image path.

An icon or silhouette that takes its color from `image-color` needs only its alpha channel. Put `mask://` in front of the path to store one byte per pixel on the GPU in Unreal instead of four. The source file and the initial RGBA decode stay the same size.

```html
<img src="mask://HUD/icons/skull.png" style="width: 48dp; height: 48dp; image-color: #68dcff;"/>
```

- Start the path at DevUI, even in a nested document or stylesheet. Use forward slashes and omit any leading slash, `.` or `..` segments.
- VaCuus ignores the file's own colors and draws white through its alpha channel. A JPEG has no alpha and fills its whole rectangle.
- `image()` decorators and `@spritesheet` sources accept the same prefix.
- Pass the full source to `vacuus.releaseTexture`, including `mask://`. The same file with and without the prefix is two textures.

Standalone Preview renders the same tint and opacity using an RGBA texture. Measure GPU memory in Unreal.

## Optimize SVG files

```sh
vacuus assets optimize Web/vectors --out Content/DevUI/HUD/icons --json
```

The input can also be one SVG. The destination is a separate directory. The command keeps relative paths and reports input and output byte counts in `images`. It removes ordinary XML comments, the XML declaration and redundant markup whitespace. It keeps license notices, text spacing, paths, IDs, numeric precision, CSS and CDATA. Packing uses the same optimization in temporary files.

Use trusted, self-contained UTF-8 artwork. The optimizer rejects external resources, DTDs, embedded images, scripts, event handlers, animation elements, duplicate IDs and missing local paint references. It handles a static subset of SVG and provides no security boundary for untrusted uploads. Check visually important output in Preview.

## Define themes

```json
{
  "colors": { "panel": "#162534", "accent": "#ffd500", "text": "#ffffff" },
  "metrics": { "gap": "8dp", "radius": "4px" },
  "fonts": { "body": "LatoLatin" },
  "variants": {
    "night": { "colors": { "panel": "#0c1123" }, "metrics": { "gap": "12dp" } },
    "contrast": { "colors": { "panel": "#000", "text": "#ff0" } }
  }
}
```

Use unique lowercase kebab-case token names across groups. Variants can override only existing tokens of the same kind. The generator rejects unknown keys and values that could inject additional RCSS.

| Group | Accepted values |
| --- | --- |
| `colors` | Hex RGB or RGBA with 3, 4, 6 or 8 digits |
| `metrics` | Decimal strings with `px`, `dp`, `em`, `rem`, `vw`, `vh` or `%` |
| `fonts` | A registered family or an object such as `{"family":"HudFace","src":"fonts/Hud.ttf"}` |

The object form also emits `@font-face`. Its bare TTF or OTF path starts at DevUI. Put the font there and run the audit to check reachability. See [typography](typography.md) for fallback and shaping.

`tokens.rcss` sets `--vc-<key>` on `body`. Apply `vc-theme-night` to a subtree or `vc-theme-default` to reset it. Each variant contains the full resolved palette, so a nested variant inherits its unspecified values from the base. The TypeScript file defaults to `tokens.ts` beside the RCSS. Use `--ts` to place it in your app.

```ts
import { themes, themeClasses, tokens, type ThemeName, type ColorToken } from './tokens';

const mode: ThemeName = 'night';
const id: ColorToken = 'accent';
const color = themes[mode][id];
const className = themeClasses[mode];
const defaultGap = tokens.gap;
```

The module also exports `Theme`, `MetricToken` and `FontToken`. Pass `themes[mode]` to the [SafeArea](game-components.md) `tokens` prop when using those components. Its inline defaults otherwise override inherited variables. Player high-contrast preferences still take precedence.

## Check the shipping dependencies

```sh
vacuus assets audit Content/DevUI --plugin Plugins/Inventory/Content/DevUI --json
```

Pass a single RML file to follow that document, or a DevUI directory to start from all its shipped RML files. For a file, the nearest `DevUI` ancestor is the default root, falling back to the file's directory. Use `--root` for a different root. Supply other enabled plugin DevUI directories with repeated `--plugin` options in lookup order. VaCuus itself comes first and the project comes last. Add `--pack-plugin-demos` only if your project sets `bPackPluginDemos=True`.

The JSON report includes `ok`, `checks`, `documents`, `dependencies` and `bundle`. Each check has a level, code, message and, where applicable, a path. Bundle counts cover every eligible file in the supplied roots. Dependencies are the statically visible references from the selected documents.

The audit checks missing and case-mismatched paths, root escapes, unsupported packed extensions, excluded `Tests` directories, excluded plugin demos, shadowed files and differences between loose and cooked lookup. It follows linked sheets and scripts, images, font sources, spritesheets, image and SVG decorators, SVG image links and Lottie image assets. It checks sprite names and PNG rectangle bounds. SVG decorator paths start at the document. Font sources start at DevUI. Raster decorators and sprite sources start at the stylesheet.

The audit records runtime references such as `unreal://` and model expressions separately. It cannot discover paths assembled in JavaScript, evaluate every selector or verify the project's actual cook configuration. Exercise dynamic screens in Preview and check the packaged game.

## Verify a cooked or staged game

Supply `--include-list` for dependencies chosen dynamically by game logic. Each file is a JSON array of DevUI-relative paths. Repeat the flag to combine lists. For instance, Expedition's scripts pick costumes, terrain and items at runtime. The [example list](../../Web/apps/expedition/assets.json) adds those files to the document's static dependencies.

```sh
vacuus verify-stage Content/DevUI/Expedition/expedition.rml --pack-plugin-demos \
  --include-list Web/apps/expedition/assets.json --staged Saved/StagedBuilds/Windows \
  --manifest Reports/UI-pak.log --json
```

Generate that log with UnrealPak's `-List` option. Both a common mount point followed by relative filenames and full paths are supported. The clip under `Content/Movies` is a separate NonUFS runtime dependency outside DevUI. [Media setup](expedition-integration.md) covers the codec and file location.

**Requires the VaCuus 2.3 Web CLI.** Run `verify-stage` after cooking or packaging. The command first audits source references as above. It then checks the selected documents and every statically reachable dependency against a single game's output. For example, if the panel links an RCSS file that loads an atlas, the check includes all three files. Add repeated `--include` arguments for known paths chosen by scripts or models. Each adds one DevUI-relative file. The report keeps `unreal://` and model expressions in `dependencies` with `runtime: true`.

### Loose development files

```sh
vacuus verify-stage Content/DevUI/HUD/panel.rml --staged Saved/StagedBuilds/Linux --mode loose --include fonts/LatoLatin-Regular.ttf --json
```

Pass a platform directory containing the game folder, or the game folder itself. The command distinguishes project `Content/DevUI` from `Plugins/<Name>/Content/DevUI` and engine plugin roots. Use the same `--root`, `--plugin` and `--pack-plugin-demos` options as the audit. For a single project tree you can also point directly at its staged `Content` or `DevUI` folder. Choose **loose** in CI when a missing or stale physical file must fail the build, even if a manifest lists it.

### Pak and IoStore listings

```sh
vacuus verify-stage Content/DevUI/HUD/panel.rml --staged Saved/StagedBuilds/Windows --mode manifest --manifest Logs/Manifest_UFSFiles_Win64.txt --json
```

The CLI looks for `Manifest_UFSFiles_*.txt` at the stage root. Some platforms leave it in the Unreal Automation Tool log directory. Use `--manifest` to supply the matching UFS file, a PrePak UFS mapping, UnrealPak `-List` output, UnrealPak CSV or IoStore `-List=<file.utoc> -CSV=<list.csv>` output. Explicit listings replace automatic discovery. Pass multiple files in load order, with patch CSVs after the base. The CLI honors CSV deletion records and matches IoStore container names to staged pairs. Check NonUFS files on disk.

Use listings from the **same build and platform**. The check needs a nonempty `.pak` or matching nonempty `.utoc` and `.ucas` files. It does not open or decrypt archives. A UFS listing can describe packaging inputs and a detached listing can be stale. Use loose mode on a trusted extraction for byte comparisons.

### Cooked VaCuus bundle

Use the full `BundleAssetPath` from the [shipping setup](setup.md). Run `vacuus.DumpBundle` in a packaged Development game after the bundle mounts. Supply its log with the stage from that run.

```sh
vacuus verify-stage Content/DevUI/HUD/panel.rml --staged Saved/StagedBuilds/Linux --bundle /Game/Bundles/MyUIBundle.MyUIBundle --manifest Logs/Manifest_UFSFiles_Linux.txt --bundle-dump Logs/Game.log --json
```

A cooked package can contain hundreds of UI files under one `.uasset` name. The command checks for the package on disk or in a listing, then selects the matching **MOUNTED** record from the last dump. It checks index completeness, alignment, paths and source file sizes. The JSON includes the recorded hash. Equal-length edits can go undetected because the CLI does not recompute the bundle hash. A package without a dump gives `stage.index` and exits with an error. For a Shipping build without console or log access, compare the cook hash to your validated build and smoke-test the packaged UI.

### Interpret the result

| `stage.evidence` | What a successful check establishes |
| --- | --- |
| `loose-bytes` | Every required file matched its source byte for byte at the correct mount point. |
| `manifest-paths` | The supplied or discovered listings contain the required paths. |
| `bundle-index` | The package was found and its reported mounted index matches the expected names and sizes. |
| `unverified` | The available artifacts cannot establish coverage. This fails the check. |

Default `--mode auto` selects bundle verification with `--bundle`, otherwise prefers a loose check as soon as any required file is present on disk. A partial loose tree fails even if the remaining names appear in a listing. With containers alone, the command requires listing evidence. An opaque archive without a listing gives `stage.opaque`. Check the top-level `ok` value and exit code before using `stage.evidence`. The `stage.files` array shows each dependency and result. The spelling `vacuus assets verify-stage` also works.

## Catch stale generated files

Add `--check` to `assets pack`, `assets optimize` or `tokens` using the original input and output options. It regenerates in memory or scratch space and reports missing or changed outputs without writing to the destination. Text comparisons accept CRLF. For byte comparisons of PNGs use matching Node and Preview versions on the same rendering environment. The commands leave unrelated files and outputs from removed inputs in place.

All commands support `--json` and emit one JSON record. Exit codes are `0` for success, `1` for data errors or stale output and `2` for usage errors.
