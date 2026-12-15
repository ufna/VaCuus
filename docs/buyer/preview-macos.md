# Standalone Preview on macOS

Download the `macos-preview-package` artifact from a successful [Apple Silicon Preview build](https://github.com/ufna/VaCuus/actions/workflows/preview-macos.yml?query=branch%3Amaster) while signed into GitHub. Extract the inner `vacuus-preview-macos-arm64.zip` or build the CLI and its C++ renderer from the VaCuus checkout. Both run without Unreal. The renderer creates a hidden SDL OpenGL window, so use a Mac with a logged-in desktop session. You can run commands over SSH into that session. Leave `SDL_VIDEODRIVER` unset.

## Run the portable archive

The arm64 package targets macOS 13. It was tested on Apple Silicon running macOS 27.2.1. Its binaries have local ad hoc signatures. If your Mac requires notarized binaries, use the source build below. The package includes its own libraries and licenses. You supply the checkout's `Content/DevUI` fonts and samples, plus FFmpeg with libx264 for optional video.

Start at the root of a matching checkout with Git LFS assets present. Extract into a fresh `Intermediate/Preview` directory, keeping the executables and `lib` together.

```sh
mkdir -p Intermediate/Preview Saved/Preview
ditto -x -k "$HOME/Downloads/vacuus-preview-macos-arm64.zip" Intermediate/Preview
V="$PWD/Intermediate/Preview/vacuus"
doc="$PWD/Content/DevUI/Northbound/northbound.rml"
"$V" preview "$doc" --size 1600x900 --frame 95 --strict --a11y --expect equip \
  --out Saved/Preview/gear.png
"$V" preview "$doc" --size 1600x900 --click equip --frame 95 \
  --strict --a11y --expect elevation --out Saved/Preview/climb.png
```

Each invocation writes a PNG and a JSON report. To check a repeat capture, rerun the second command with `--baseline Saved/Preview/climb.png` and a different output filename. Expect zero changed pixels on the same setup. Pin the renderer, OS, fonts, resolution and frame when recording baselines.

The CLI finds shared assets relative to its enclosing `VaCuus.uplugin`, independently of the current directory. For an installation outside a checkout, run `export VACUUS_DEVUI="$PWD/Content/DevUI"` from the plugin root before invoking the CLI. Keep this absolute path pointed at the folder containing `fonts/LatoLatin-Regular.ttf`.

## Build for local use

Install Xcode or its Command Line Tools, Rust 1.88+ with Cargo, Git LFS and Homebrew. Run the following in a native arm64 shell at the checkout root. Install `ffmpeg` as well to exercise the video test with `ffprobe`.

```sh
git lfs pull
brew install cmake ninja pkgconf sdl2-compat sdl2_image freetype libpng json-c harfbuzz icu4c
export PKG_CONFIG_PATH="$(brew --prefix icu4c)/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
cmake -S Tools/Preview -B Intermediate/Preview -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build Intermediate/Preview --parallel 8
ctest --test-dir Intermediate/Preview --output-on-failure
```

This build uses local libraries. Keep them installed. The [automated preview guide](preview.md) covers model fixtures, device prompts, watch mode, image comparison and the full Northbound video command.

## Rebuild the portable archive

Install the same compiler, Cargo, Git LFS and Python 3.9+. Only CMake, Ninja and pkgconf are needed from Homebrew for this build.

```sh
brew install cmake ninja pkgconf
python3 Tools/Preview/package-macos.py
```

The script verifies the SHA-256 of each native dependency archive, builds into a temporary directory, redirects library references to the local `lib` folder, signs each binary and runs CTest. It verifies a Northbound capture from the extracted archive before writing `Intermediate/Preview/vacuus-preview-macos-arm64.zip`. SDL2 compatibility loads SDL3 at runtime, so retain `lib/libSDL3.dylib` even though it does not appear in the renderer's direct dependencies.
