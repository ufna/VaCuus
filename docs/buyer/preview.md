# Automated UI preview

VaCuus Preview renders a document on Windows x64, macOS on Apple Silicon or Linux without launching Unreal. Each capture gives your agent a PNG and a JSON report.

For Windows and macOS, extract the portable tool below into `Intermediate/Preview` under the **VaCuus 1.8.0** plugin root. The [engine ZIP](setup.md) includes the fonts, demo documents and prebuilt JavaScript in `Content/DevUI`. The Preview executables ship separately.

For a source build, clone the [matching release](https://github.com/ufna/VaCuus/tree/v1.8.0) with Git LFS enabled. The engine ZIPs omit the standalone build tools and OpenGL backend.

```sh
git clone --branch v1.8.0 --depth 1 https://github.com/ufna/VaCuus.git
cd VaCuus
git lfs pull
```

Edit the RML, RCSS or TSX source, rebuild a changed TSX bundle, then capture each required state. Read the report and compare the PNG. Apply any corrections to the source and repeat. Keep screenshots outside the document root.

## Choose a desktop build

| Host | How to get started |
| --- | --- |
| [Windows x64](preview-windows.md) | [Download the Windows ZIP](https://github.com/ufna/VaCuus/releases/download/v1.8.0/VaCuus-1.8.0-Preview-Windows-x64.zip) or build with MSYS2 UCRT64. Run `vacuus.exe` from PowerShell. |
| [macOS on Apple Silicon](preview-macos.md) | [Download the arm64 ZIP](https://github.com/ufna/VaCuus/releases/download/v1.8.0/VaCuus-1.8.0-Preview-macOS-arm64.zip) or build with Xcode tools. Use a logged-in desktop session. |
| [Linux](#build-once-on-linux) | Build from source. Use SDL offscreen and a hardware or Mesa driver. |

Keep both executables and their libraries in `Intermediate/Preview`. To use them elsewhere, set `VACUUS_DEVUI` to an absolute path to the checkout's `Content/DevUI`. It supplies shared assets such as the default font. Save a separate image baseline for each OS, driver and font set.

## Build once on Linux

Use a C++20 compiler, CMake 3.20+, Ninja, Rust 1.88+ with Cargo, Git LFS and pkg-config. Install development packages for SDL2, SDL2_image, FreeType, libpng and json-c. Install HarfBuzz and ICU to exercise shaped text. The SDL offscreen driver needs OpenGL 3.3, which can run on Mesa software rendering in CI. The checkout needs the LFS font files. Commands below run from the plugin root.

```sh
cmake -S Tools/Preview -B Intermediate/Preview -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build Intermediate/Preview --parallel 8
ctest --test-dir Intermediate/Preview --output-on-failure
```

CMake builds the Rust command and the adjacent C++ renderer. Keep them together and rebuild after moving the checkout or changing the renderer. The executable also works through `node Web/packages/cli/bin/vacuus.mjs preview`. The sample includes a built bundle, so running it needs no npm install.

## Capture and test a state

```sh
V=Intermediate/Preview/vacuus
doc=Content/DevUI/FieldKit/kit.rml
"$V" preview "$doc" --strict --a11y --expect gear-compass --expect pack --out Saved/Preview/kit.png
"$V" preview "$doc" --click gear-cell --focus pack --expect detail --out Saved/Preview/cell.png
printf '%s\n' '{"kit":{"Selected":"cell"}}' > Saved/Preview/model.json
"$V" preview "$doc" --data Saved/Preview/model.json --focus pack --baseline Saved/Preview/cell.png --out Saved/Preview/from-data.png
```

Use a separate output per state. The last command requires the model and the click to produce the same image. Both captures focus the same button. A baseline must be an RGBA8 PNG with matching dimensions. Pin fonts, GPU driver, DPI, renderer and capture frame for reproducibility. `--tolerance 2 --max-changed 12` allows up to 12 pixels with a difference greater than 2 in any channel, including alpha.

- `--root` sets the asset root. The default is the closest `DevUI` directory or the document's parent. Files resolve inside this root, then the checkout's `Content/DevUI`. Use unique names for project files. The engine resolves plugin content first.
- `--data` takes a UTF-8 JSON object keyed by model name. Each model is an object. Nested fields and arrays work in RML bindings. `vacuus.model('kit').get('Selected')` also reads the fixture.
- `--size 1920x1080 --dpi 1.5 --frame 12` captures at 200 ms. The default is 1280×720, DPI 1 and frame 2. Simulation starts at tick zero with a fixed 60 Hz clock. `--font` adds a root-relative font.
- `--click ID` dispatches a programmatic click after the initial update. `--focus ID` requests focus before capture. Check hit testing, game input and controller navigation in the engine.
- `--input-device keyboard|gamepad|touch` selects the prompt family for the entire capture. The default is `keyboard`, including mouse controls. Try the [radio demo](game-components.md#check-the-radio-demo) with each value. The game handles live device transitions.
- `--expect ID` requires a visible, nonempty box. Repeat it for each required ID. Inspect coordinates to check clipping and overlap. `--a11y` checks control names, tab reachability and image descriptions. Always use unique IDs.
- `--watch` observes the document, model, baseline and loaded dependencies. It emits one JSON line per capture and stays alive after errors. Run the existing `vacuus dev` bundler alongside it for TSX changes.

## Record motion

Install FFmpeg with libx264 on PATH. Pass `--video` to write a silent H.264 MP4 beside the final PNG and JSON report. Use even dimensions. This example includes one trip and the return to gear selection.

```sh
Intermediate/Preview/vacuus preview Content/DevUI/Northbound/showcase.rml \
  --video --size 1600x900 --frame 1056 --strict --a11y --expect equip \
  --out Saved/Preview/Northbound/Northbound.png
```

The renderer streams tick zero and every second simulation tick to FFmpeg at 30 fps. The PNG always captures the requested tick. This gives 529 video frames for the example above. Transparent areas in the video composite over black. Video and watch mode are mutually exclusive. Read the `video` field on a successful record. Rendering and encoding time do not measure in-game frame rate.

## Machine contract

Parse stdout as JSON Lines. Accept a capture only when `ok` is true. Read `report` for the full JSON with a flat `elements` array. Each entry gives the parent index, tag, optional id, classes, text, projected border box in view pixels, visibility and focus state. A failed render may leave a previous image on disk. Check the current record before reading a file. Exit 0 means pass, 1 means a failed capture, assertion, audit or comparison, and 2 means invalid arguments or an operational error. Argument parsing errors print usage on stderr. `--strict` also fails on warnings.

## Scope of a capture

The tool compiles the plugin's RmlUi layout, vector adapter and QuickJS sources. A small preview DOM adapter supports bundled scripts, timers and read-only model fixtures. Bundle module imports first. The clock drives timers and animation frames. Game callbacks, live game state, localization tables and native IME are unavailable. Use trusted UI sources only.

Offscreen GL renders into a transparent surface. Unreal materials, scene sampling, world depth, engine font atlases and final Slate composition require engine validation. MSDF text uses the available preview font path. A clean capture alone cannot certify pixel equivalence to the engine. Check [runtime accessibility](accessibility.md), [layer effects](layers.md), [typography](typography.md) and [world panels](world-tonemap.md) in the target build.
