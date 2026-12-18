# Visual audit for agents

> **Requires VaCuus 2.1 or later.** Use the matching version of Preview. For examples and build tools, use the [release source](https://github.com/ufna/VaCuus/tree/v2.4.1) with Git LFS enabled.

Run `vacuus audit` on a trusted document to find repeated icons, missing image content, clipping and momentary layout jumps. The command renders the document locally, runs its scripts, and returns JSON with the affected IDs, source hints and paths to image evidence. Use the same CLI and renderer build. See [Preview setup](preview.md) for installation and the TSX build workflow.

## Audit the Gear screen

From a source checkout, use a fresh output directory for each run.

```sh
V=Intermediate/Preview/vacuus
"$V" audit Content/DevUI/SummitOps/ops.rml \
  --click tab-pack --expect stock-23 --frame 22 --size 1600x900 \
  --out Saved/Preview/gear-audit
```

The same command works through the Node wrapper with `node Web/packages/cli/bin/vacuus.mjs audit`. After changing TSX, rebuild the document first. For example, run `node Web/packages/cli/bin/vacuus.mjs build --app Web/apps/summit-ops`.

Gear has a virtual grid. The check considers the four visible rows and skips cells mounted beyond the scroll window. If the item lookup uses just the column index, the first column repeats on `stock-0`, `stock-6`, `stock-12` and `stock-18`. An agent can read these IDs, open the crop, inspect the binding in `ops.tsx` and follow it to `cargoAt` in `cargo.ts`. Preserve the absolute item index when rendering a recycled cell.

## Read the evidence

Read `audit.json` or parse the identical JSON object on stdout. Exit 0 means every case passed. Exit 1 means at least one case had findings, a failed assertion or a capture error. Exit 2 indicates a command, manifest or output-directory error. Failed cases do not prevent later captures.

| Field | Meaning |
|---|---|
| `version`, `ok`, `count`, `failed` | Report schema version and matrix result |
| `cases[].document`, `image`, `report` | Source document, final screenshot and raw Preview report with geometry, motion and style details |
| `cases[].diagnostics`, `error` | Native messages or a case that could not be captured |
| `cases[].imagesChecked`, `findingCount`, `findings` | Number of images examined, total findings and bounded evidence |
| `findings[].code`, `ids`, `tick`, `suggestion` | Check name, named owners, simulation tick and a suggested fix |
| `findings[].screenshot`, `screenshotTick`, `crop.image`, `crop.bounds` | Full evidence frame and an optional crop. Bounds use physical pixels in left, top, width, height order. |
| `findings[].elements` | Element index in the raw report, owner ID, class, source asset, box and pixel contribution where measured |
| `elements[].location` | RML line when a literal attribute uniquely matches, plus winning stylesheet declarations and optional inferred TSX location |

A TSX hint comes from an unambiguous literal ID, class or asset attribute in the bundled inline source map. The report marks it `inferred: true`. Dynamic bindings, multiple matches or stripped sources can leave it absent. The path is the map's own source identifier. Audit reads embedded source text and never follows file references from the map.

For example, to extract the affected controls and suggested fixes with jq, run

```sh
jq '.cases[] | select(.ok == false) |
  {case, error, diagnostics, findings: [.findings[]? | {code, ids, tick, crop, suggestion}]}' \
  Saved/Preview/gear-audit/audit.json
```

## Checks and intentional patterns

| Check | Trigger |
|---|---|
| `repeated-icon-column` | At least three matching icons in separate rows with centers aligned within 3px in a group containing other assets |
| `repeated-icon` | The same icon across distinct labels or an otherwise varied list. Unlabelled uniform bullets and incidental pairs in small groups are left alone. |
| `empty-image` | Zero area, missing image source or no measurable change when hiding a visible leaf image. Check occlusion, contrast and opacity as well as file loading. |
| `clipped-image` | An ancestor or viewport removes more than 10% of the projected image box. Large illustrations covering at least half the viewport may bleed. |
| `transient-shift` | A named element moves or resizes by at least 4px and returns within 1px on the next tick |
| `transient-hidden` | A named element disappears for one tick and returns to the same box |

Icon checks group nearby UI structure by container and icon class. They compare size, source and rendered color. A similar nontrivial 32×32 occupancy mask and color can also expose copies with different filenames. These are heuristics. Review the crop before changing a binding.

Image contribution is measured by hiding leaf `img` and `svg` elements and repainting the same tick. The original screenshot is saved first. Overlapping images are measured in separate passes so a background cannot supply the foreground icon's pixels. A transparent image, a fully obscured one and an image indistinguishable from its background can all produce zero changed pixels. Inline SVG works without a `src` attribute. Image analysis covers the final state. It skips hidden subtrees, fully offscreen content and scroll overscan. Decorator images and arbitrary shader output have no individual image probe.

- Use `--allow-repeat stock` or place `data-audit-allow-repeat="true"` on the intended container. This preserves image visibility, motion and layout checks.
- Use `--ignore sparkle` or `data-audit-ignore="true"` for a deliberately transient subtree. Explicit assertions such as `--expect` and `--stable` remain active.
- Use `--motion-from 30` to skip an entrance. Use `--min-excursion 8` to change the out-and-back threshold. For a strict stationary target, use `--stable score --max-shift 0.5`.
- Preview's general layout checks run by default. Use `--no-layout` to disable the automatic checks while retaining image probes. An explicit matrix layout or locale check still applies. The raw Preview report preserves original diagnostics, including deliberate image bleed that the visual audit filters out.
- Add `--a11y` to check accessibility. Add `--strict` to fail on renderer warnings.

## Run a matrix

```sh
"$V" audit Tools/Preview/screens.json --out Saved/Preview/matrix-audit
```

The command expands the same [screen matrix](preview.md) as `vacuus batch`, including viewport, device, locale, scenario and data combinations. Put per-screen options inside the manifest. Paths resolve from its directory. For one document, pass `--scenario`, `--data`, `--input-device`, `--dpi`, `--font`, `--root`, `--locale`, `--focus` or `--click` directly.

Each case reports up to 128 findings with up to 32 elements per finding and 16 crops. For transient evidence the CLI replays up to four distinct earlier ticks, truncating the scenario at the requested time. Check `screenshotTick` against `tick` before using a crop to diagnose timing. The final frame remains available if an additional replay exceeds the limit. Use deterministic inputs and scripts because replay executes the document again. A case that exceeds 4,096 on-screen image targets, 16 overlapping passes or 128 Mi projected image pixels reports an error.

The regression suite in `Tools/Preview/tests/visual_audit.rs` exercises the real Gear bundle in a temporary directory, restores its original indexing, and covers transparent images on a backdrop, copied icons, color variants, scroll overscan and single-tick regressions.
