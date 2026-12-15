# Standalone Preview on Windows

Use the x64 build with a desktop session and an OpenGL 3.3 driver. Preview renders into a hidden window. The command runs without Unreal or Node. Install FFmpeg with libx264 and ffprobe on PATH for video.

## Run the portable build

Open a successful [Windows Preview build](https://github.com/ufna/VaCuus/actions/workflows/preview.yml?query=branch%3Amaster) for the same commit as your checkout. Download the `vacuus-preview-windows-x64` artifact while signed into GitHub. Extract the entire archive into a fresh `Intermediate\Preview` folder. Keep the DLLs next to the two executables. The portable tool uses your system graphics driver.

From the checkout root in PowerShell, run

```powershell
git lfs pull
$V = ".\Intermediate\Preview\vacuus.exe"
$doc = "Content\DevUI\Northbound\northbound.rml"
& $V preview $doc --size 1600x900 --frame 95 --strict --a11y --expect equip --out Saved\Preview\gear.png
& $V preview $doc --click equip --frame 95 --expect elevation --out Saved\Preview\climb.png
& $V preview Content\DevUI\RadioLog\radio.rml --frame 90 --input-device gamepad --expect radio-key --a11y --out Saved\Preview\radio.png
```

Read the JSON record on stdout and the detailed JSON file beside the PNG. The CLI locates shared fonts and assets under the enclosing plugin checkout. To install elsewhere, set `$env:VACUUS_DEVUI = (Resolve-Path .\Content\DevUI).Path` before invoking the CLI.

## Build from source

Install the native x64 Rust MSVC toolchain with Cargo, the Visual Studio C++ build tools and Windows SDK for Rust's linker, Git LFS and MSYS2. In an updated **UCRT64** shell, make sure `cargo --version` reports Rust tooling 1.88 or later. Run from the checkout root.

```sh
export PATH="$(cygpath -u "$USERPROFILE")/.cargo/bin:$PATH"
pacman -S --needed --noconfirm mingw-w64-ucrt-x86_64-{gcc,cmake,ninja,pkgconf,SDL2,SDL2_image,freetype,libpng,json-c,harfbuzz,icu,ffmpeg,python}
cmake -S Tools/Preview -B Intermediate/Preview -G Ninja -DCMAKE_BUILD_TYPE=Release -DVACUUS_PREVIEW_PORTABLE=ON
cmake --build Intermediate/Preview --parallel 4
ctest --test-dir Intermediate/Preview --output-on-failure
bash Tools/Preview/package-windows.sh
```

The build produces a native Rust driver and an adjacent C++ renderer. The packaging script gathers their runtime libraries and licenses into `Intermediate/Preview/portable` and verifies the staged copy with a restricted PATH. Move an existing portable directory aside before packaging again.

For software rendering on a build worker, follow the [workflow](https://github.com/ufna/VaCuus/blob/master/.github/workflows/preview.yml). Keep separate baselines for software and hardware drivers. See [automated preview](preview.md) for watch mode, fixture data and pixel comparisons.
