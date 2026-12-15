# Isolated Unreal UI comparison

Use one host per plugin to isolate library globals and registration. The host is a Linux UE 5.9 development project. It needs no game assets. The Rust command generates both RML fixtures and verifies that the rendered workload is present before reporting CPU time.

## Run

Build [the CLI](../../docs/buyer/preview.md) once. Copy `Tools/Benchmark` into two fresh project directories outside the plugin. In the first project, enable VaCuus in `UiBench.uproject` and add its parent plugin directory to `AdditionalPluginDirectories`. For example, with the path adapted to your checkout, add these fields after `FileVersion`.

```json
"AdditionalPluginDirectories": ["/absolute/path/to/Host/Plugins"],
"Plugins": [{"Name": "VaCuus", "Enabled": true}],
```

Keep the second implementation in the other project's `Plugins` directory. Its adapter is any enabled `UWidget` with a reflected `void LoadDocument(FString)` accepting a project-relative path. Supply the class path via a private environment variable. The public label is **Competing UI plugin**. Keep host logs private, as Unreal logs plugin names and command lines.

Use absolute paths to the engine directory containing `Engine`, two host directories and the CLI built from this checkout. Complete both builds before launching any editor.

```sh
for project in "$NATIVE" "$PEER"; do
  "$UE/Engine/Build/BatchFiles/Linux/Build.sh" UiBenchEditor Linux Development \
    -project="$project/UiBench.uproject" || exit 1
done
mkdir -p Saved/UiBench
run_ui_case() {
  host="$1"
  name="$2"
  shift 2
  setsid --wait nohup "$CLI" benchmark --editor "$UE/Engine/Binaries/Linux/UnrealEditor" \
    --project "$host/UiBench.uproject" --out "Saved/UiBench/$name" "$@" </dev/null
}
run_ui_case "$NATIVE" umg --variant umg
run_ui_case "$NATIVE" native --variant vacuus
run_ui_case "$PEER" peer --variant peer --widget "$PEER_WIDGET"
run_ui_case "$PEER" peer-motion --variant peer --widget "$PEER_WIDGET" --animated
run_ui_case "$NATIVE" native-motion --variant vacuus --animated
run_ui_case "$NATIVE" umg-motion --variant umg --animated
run_ui_case "$NATIVE" empty --variant empty
```

Each case requires a new output directory. The host's `Saved` directory is used for transient captures and `cpu.csv`. The CLI refuses to replace these files after an interrupted run. Archive them before retrying. The two generated documents remain in `Content/DevUI` so changes to a fixture are visible on the next run.

## Workload and interpretation

- A separate `UnrealEditor -game -RenderOffscreen` process runs each case on `/Engine/Maps/Entry`. The viewport is 1280×720. The flat DPI curve matters because UMG scales its layout by the viewport's DPI multiplier. A default 720p curve shrinks the UMG tiles to about two thirds of the target size.
- There are 16 columns and 12 rows of 58×34 pixel rectangles on a black background. UMG uses a canvas of images. Both document widgets use identical RML. Motion varies opacity between 0.55 and 1 over a second using linear keyframes or the same triangle wave in the UMG driver. Normal renderer settings, including edge antialiasing and caching, remain active. VaCuus static sleep is off by default.
- Captures at frames 75 and 115 are outside the measured interval. The CLI checks interior and gap samples for every tile and rejects mismatched motion. A phase coincidence can require another run. Save the two PNGs with the samples. Do not compare a failed case.
- Warm up for 240 frames and retain the next 600 samples. Linux `CLOCK_THREAD_CPUTIME_ID` measures CPU consumed on the game thread from `OnBeginFrame` to `OnEndFrame`, including the UMG driver. The report gives median and nearest-rank p95 in microseconds. The empty case estimates host overhead. Raw numbers include the host, with no baseline subtraction.
- This test does not measure total CPU, GPU time, frame latency, input, text, binding throughput or a complete game HUD. Both plugins may offload work to other threads. Compare repeated runs in rotating order on an idle machine before drawing performance conclusions. Record engine, build, hardware and settings with each comparison.

## Local results on 2026-12-15

Linux, UE 5.9 Development, Vulkan, Ryzen 9 7950X3D, GeForce RTX 3090 Ti. Each entry below summarizes three separate processes launched in rotating order. All 21 runs passed the screenshot checks. The [individual measurements](measurements.json) include both percentiles for every run. The table shows the median of each percentile across runs in **microseconds of game-thread CPU per frame**. Parentheses give the range of the three run medians.

| Variant | Static p50 (range) | Static p95 | Animated p50 (range) | Animated p95 |
| --- | ---: | ---: | ---: | ---: |
| VaCuus | 451 (432–498) | 654 | 572 (554–630) | 1,050 |
| Competing UI plugin | 501 (427–525) | 870 | 743 (687–936) | 1,087 |
| UMG | 611 (543–626) | 943 | 637 (592–672) | 978 |
| Empty host | 424 (412–449) | 615 | — | — |

The empty host accounts for most of the static measurement. The ranges for the two document renderers overlap in that case. With opacity animation, VaCuus had the lowest median and UMG the lowest p95. Three runs on one machine leave substantial uncertainty, especially for the tails. These figures describe this tile workload only.
