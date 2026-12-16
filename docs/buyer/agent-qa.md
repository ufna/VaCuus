# Agent QA in Preview

Use trusted local RML, scripts and game sessions. All the commands below produce JSON on stdout. Keep the capture, generated tests and reports private. Fixtures, scenario steps, labels, screenshots and scripts can contain player data.

## Record, assert and replay

Start the development game with `-VaCuusAgent=qa`. Run the first command before exercising the shop and the second when finished. Use a fresh directory per recording.

```sh
vacuus record start --project Demo.uproject --session qa --out Saved/Shop --state
vacuus record stop --project Demo.uproject --session qa --out Saved/Shop
vacuus expect Saved/Shop --root Content/DevUI --out Saved/shop-test.json
vacuus preview Saved/Shop --root Content/DevUI --scenario Saved/shop-test.json --out Saved/shop.png
```

Recording exports the starting model fixture and timed input. Add `--state` to **start** to include subsequent model changes. The matching MCP tool is `vacuus_record_start` with arguments such as `{"view":7,"state":true}`. Omitting `state` leaves subsequent model changes out. Check the skipped action count before trusting a recording.

`expect` replays the recording offline, observes named controls at action boundaries and compares them with the last paint. It inserts assertions for changes in visibility, direct display text, disabled state, newly gained focus and added classes. It replays the candidate in a fresh document and publishes it only after verification. An existing output is preserved. These checks describe what Preview reproduced. Review the intended behavior before adopting the file as a regression test. A pre-existing defect could be recorded as the expected outcome.

- Use repeated `--target buy --target balance` to restrict the IDs and assert their final state even when unchanged. Add `--final-only` to omit intermediate assertions.
- For a hand-authored sequence, run `vacuus expect shop.rml --scenario steps.json --data data.json --target balance --out verified.json`.
- Give controls unique IDs. `data-record-ignore` excludes a subtree from observation. The generator skips password fields, form values and nested or long text. It preserves the input scenario, including any text and model operations already recorded.
- Recording folders supply the initial model, display size and DPI. Pass `--root` for the trusted DevUI tree. The capture cannot choose this root.

### Timed model fixtures

A model step replaces one or more bound top-level fields. Start with `{"hud":{"coins":20,"items":[]},"shop":{"busy":true}}` in `data.json`. Supply this scenario alongside it.

```json
[
  {"wait": 2},
  {"model": {"name": "hud", "values": {"coins": 15, "items": [{"name": "Fuel"}]}}},
  {"model": {"name": "shop", "values": {"busy": false}}},
  {"wait": 1},
  {"expect": {"id": "balance", "text": "15"}}
]
```

Keep updates from the same game pulse adjacent. Preview applies consecutive model steps as one batch. All model values are available before the first `onModelChange` callback. Each changed model receives one notification in order of first appearance. A wait or another operation starts a new batch.

Objects and lists are replaced as a whole. Preserve the field shape (scalar, object or array) and bind the model and field in the starting fixture. Each replay starts from that fixture. Scenarios including generated assertions have a combined limit of 1 MiB, 512 steps and 3,600 ticks at 60 Hz. `verify-engine` rejects model steps before launching Unreal. Use `preview`, `audit` or `explore` to replay them offline.

## Explore focus and navigation

```sh
vacuus explore Saved/Shop --root Content/DevUI --out Saved/Routes --follow inventory
vacuus explore menu.rml --input-device gamepad --keys up,down,left,right,back --depth 0 --out Saved/Pad
vacuus explore screens.json --max-states 80 --settle 4 --out Saved/MatrixRoutes
```

Each branch replays from a fresh document with the same starting fixture and optional scenario. Keyboard exploration tries Tab and Shift+Tab. Gamepad exploration tries four directions. `--keys` overrides these choices. A screen is identified by its ordered visible controls, their focusability and the pressed or checked controls. A state pairs a screen with the focused ID. Screens with equivalent control sets and different text can share a state. Use stable IDs and separate fixtures for business states that need independent coverage.

By default Preview follows one level of activation on focused buttons, tabs, links and menu items with IDs. `--follow ID` restricts activation to selected controls. Use `--depth 0` for navigation alone. `--settle` waits two ticks by default after each action. Extend it for delayed transitions.

Inspect `explore.json` for screens, states, edges and findings. Each state includes a PNG and a replayable scenario. Pass the scenario to `preview` with the original fixture and display options. An `unreachable-control` was visible and enabled but never focused. A `focus-trap` identifies a closed group of navigation states that cannot reach another eligible control. Test intentional modal exits with `--keys tab,shift+tab,escape`. Use `--ignore ID` or `data-explore-ignore` for a deliberately excluded subtree. `exploration-incomplete` means the state limit was reached (default 48, maximum 256). Increase the limit or focus the search before judging reachability.

## Motion and performance budgets

```sh
vacuus audit hud.rml --frame 90 --motion-from 12 --profile --out Saved/Profile
vacuus audit hud.rml --frame 90 --motion-from 12 --max-acceleration 18 --max-jerk 28 --budget budget.json --out Saved/Check
```

Preview tracks named border boxes per 60 Hz tick. It measures changes in x, y, width and height in physical pixels. Acceleration is the difference of consecutive velocities in px/tick². Jerk is the change in acceleration in px/tick³. A gap in visibility resets the derivative history.

Automatic checks flag jerk above 32 between moving samples (both surrounding speeds at least 0.5 px/tick) and prioritize the existing transient excursion check for a one-frame return. Explicit thresholds apply to all consecutive samples, including starts and stops. Inspect the offending tick, axis, velocity samples and screenshot. The [visual audit](visual-audit.md) supplies source locations and cropped evidence when available. `preview --motion` also stores peaks in the raw JSON report.

Save a budget like this beside the `Saved` directory.

```json
{
  "baseline": "Saved/Profile",
  "maxGrowthPercent": 10,
  "defaults": {"redundantWrites": 2},
  "elements": {"balance": {"writes": 4, "geometryReads": 2}}
}
```

The optional baseline is a previous raw profile JSON or a directory of per-case reports, relative to the policy file. Keep the fixture, device, timing, viewport and DPI the same. `--budget` enables profiling automatically. Growth defaults to zero when comparing a baseline. Each ID uses its own absolute limits in preference to the defaults. The stricter of the absolute and relative limits wins. An explicitly required ID that disappears produces `profile-target-missing`. Each `profile-regression` reports the counters that exceeded their limits.

Use `writes`, `redundantWrites`, `geometryReads`, `peakSubtreeNodes`, `peakTextBytes` and `boxChanges` to gate repeatable work per element. Inspect wall-clock timings separately on target hardware.

## Stress language and font coverage

```sh
vacuus preview menu.rml --stress-locale rtl --out Saved/menu-rtl.png
vacuus audit screens.json --locale-matrix --out Saved/Languages
vacuus batch screens.json --locale-matrix --out Saved/ContactSheet
```

Each matrix case expands to its original rendering and three stress cases. `-long` doubles display text. `-rtl` sets Arabic and right-to-left direction and prefixes labels with Arabic text. `-cjk` uses Chinese language, left-to-right direction and ideographic labels. These cases test real layout, clipping and font coverage using synthetic text. Supply real translation files through the matrix's `locales` list for translation review. Use `--font` or the screen's `font` field to test a specific font.

Stress transforms run on resolved display text at the final paint. They skip inputs, textareas and subtrees marked `data-noloc`. The expanded matrix accepts at most 32 base cases. Keep `pseudo` disabled when using `--locale-matrix`.
