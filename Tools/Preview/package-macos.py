#!/usr/bin/env python3
"""Build a relocatable Apple Silicon Preview with a private dependency prefix."""
import hashlib
import os
from pathlib import Path
import platform
import re
import shutil
import subprocess
import tempfile
import zipfile

from preview_licenses import collect, collect_common

ROOT = Path(__file__).resolve().parents[2]
TOOLS = ROOT / "Tools/Preview"
OUTPUT = ROOT / "Intermediate/Preview/vacuus-preview-macos-arm64.zip"
TARGET = "13.0"
JOBS = str(min(8, os.cpu_count() or 2))

# Source builds keep newer package-manager deployment targets out of older macOS builds.
SOURCES = {
    "libpng": ("https://downloads.sourceforge.net/project/libpng/libpng16/1.6.59/libpng-1.6.59.tar.xz",
               "d80dd2a38a37f803cb9b6ac7b14bd6e74ddc3b654780a8380bdf93523fdb4389"),
    "freetype": ("https://downloads.sourceforge.net/project/freetype/freetype2/2.15.0/freetype-2.15.0.tar.xz",
                 "93cd47eb719c325107f2d3cf087d06299e944c3b48a40b55537302304dea1dd5"),
    "json-c": ("https://s3.amazonaws.com/json-c_releases/releases/json-c-0.19.tar.gz",
               "37ad0249902e301bd9052bf712e511fcc6acff4ecaad4b5900aad9ce564e26de"),
    "SDL3": ("https://github.com/libsdl-org/SDL/releases/download/release-3.4.22/SDL3-3.4.22.tar.gz",
             "60311d7eb782ba4db8dcf29c01c25e04071973a464a31dd96016dcdbe3ec9427"),
    "sdl2-compat": ("https://github.com/libsdl-org/sdl2-compat/releases/download/release-2.32.76/sdl2-compat-2.32.76.tar.gz",
                    "36494b2094f0db24abdc8881c00ac584dc2e2b610d32cb2ffcd6aeac61eea936"),
    "SDL2_image": ("https://github.com/libsdl-org/SDL_image/releases/download/release-2.8.12/SDL2_image-2.8.12.tar.gz",
                   "393f5efb50536ec13ca4f4affb69cc9966d3c3f969e6c5e701faddf9f9785381"),
    "harfbuzz": ("https://github.com/harfbuzz/harfbuzz/releases/download/15.2.0/harfbuzz-15.2.0.tar.xz",
                 "e2ec49090744383cdbe7df808c1cedaafba06a97be8dc4211fe546ba585f12cb"),
    "icu": ("https://github.com/unicode-org/icu/releases/download/release-79.1/icu4c-79.1-sources.tgz",
            "06fa63ecb521048f8082f12ad988f6b678d90cbd88aafce24cbc94902b191d99"),
}


def run(*args, **kwargs):
    subprocess.run(args, check=True, **kwargs)


def output(*args):
    return subprocess.check_output(args, text=True)


def dependencies(work, sdk):
    for name, (url, digest) in SOURCES.items():
        src = work / name
        src.mkdir()
        archive = work / url.rsplit("/", 1)[1]
        run("curl", "--fail", "--silent", "--show-error", "--location", "--retry", "3",
            "--proto", "=https", "-o", archive, url)
        if hashlib.sha256(archive.read_bytes()).hexdigest() != digest:
            raise RuntimeError(f"Bad SHA-256 for {archive.name}")
        run("tar", "-xf", archive, "--strip-components", "1", "-C", src)

    def build(name, *options, value="OFF"):
        dest = work / "build" / name
        run("cmake", "-S", work / name, "-B", dest, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
            f"-DCMAKE_INSTALL_PREFIX={sdk}", f"-DCMAKE_INSTALL_NAME_DIR={sdk}/lib",
            "-DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew;/usr/local", "-DBUILD_SHARED_LIBS=ON",
            "-DCMAKE_SHARED_LINKER_FLAGS=-Wl,-headerpad_max_install_names",
            *(f"-D{flag}={value}" for flag in options))
        run("cmake", "--build", dest, "--target", "install", "--parallel", JOBS)

    build("libpng", "PNG_STATIC", "PNG_TESTS", "PNG_TOOLS", "PNG_FRAMEWORK")
    # Keep FreeType's font engine independent of any Homebrew HarfBuzz and newer SDK-only APIs.
    build("freetype", "FT_DISABLE_HARFBUZZ", "FT_DISABLE_BROTLI", "FT_DISABLE_HVF",
          "FT_DISABLE_BZIP2", value="ON")
    build("json-c", "BUILD_STATIC_LIBS", "BUILD_TESTING")
    build("SDL3", "SDL_TESTS", "SDL_TEST_LIBRARY", "SDL_STATIC")
    build("sdl2-compat", "SDL2COMPAT_TESTS")
    build("SDL2_image", "SDL2IMAGE_SAMPLES", "SDL2IMAGE_DEPS_SHARED", "SDL2IMAGE_AVIF",
          "SDL2IMAGE_JXL", "SDL2IMAGE_WEBP", "SDL2IMAGE_VENDORED")
    build("harfbuzz", "HB_BUILD_SUBSET", "HB_BUILD_RASTER", "HB_BUILD_VECTOR", "HB_BUILD_GPU")
    icu = work / "build/icu"
    icu.mkdir()
    run(work / "icu/source/configure", f"--prefix={sdk}", "--disable-tests", "--disable-samples",
        "--disable-extras", "--disable-icuio", "--disable-static", "--enable-shared",
        "--with-data-packaging=library", cwd=icu)
    run("make", "-j", JOBS, cwd=icu)
    run("make", "install", cwd=icu)


def relocate(build, sdk):
    """Bundle only private dependencies, resolving both ICU's bare names and absolute IDs."""
    lib = build / "lib"
    lib.mkdir()
    # sdl2-compat loads SDL3 with dlopen. This edge never appears in otool -L.
    pending = [build / "vacuus", build / "vacuus-preview", lib / "libSDL3.dylib"]
    copied = set()
    while pending:
        path = pending.pop()
        if path in copied:
            continue
        copied.add(path)
        changes = []
        if path.parent == lib:
            shutil.copyfile(sdk / "lib" / path.name, path)
            changes.extend(["-id", f"@loader_path/{path.name}"])
        deps = output("otool", "-L", path).splitlines()[2 if path.parent == lib else 1:]
        for line in deps:
            source = line.strip().split(" (compatibility version")[0]
            if source.startswith(("/System/Library/", "/usr/lib/")):
                continue
            name = Path(source).name
            if source not in {str(sdk / "lib" / name), name, f"@rpath/{name}"}:
                raise RuntimeError(f"Unexpected external dependency in {path.name}: {source}")
            pending.append(lib / name)
            changes.extend(["-change", source, f"@loader_path/{(lib / name).relative_to(path.parent)}"])
        load_commands = output("otool", "-l", path)
        for rpath in re.findall(r"cmd LC_RPATH\s+cmdsize \d+\s+path (.+?) \(offset", load_commands):
            changes.extend(["-delete_rpath", rpath])
        if changes:
            run("install_name_tool", *changes, path)
        run("codesign", "--force", "--sign", "-", path)
        run("codesign", "--verify", "--strict", path)
        if "arm64" not in output("lipo", "-archs", path).split():
            raise RuntimeError(f"{path.name} has no arm64 slice")
        minimum = re.search(r"\bminos (\d+\.\d+)", load_commands)
        if minimum and tuple(map(int, minimum[1].split("."))) > tuple(map(int, TARGET.split("."))):
            raise RuntimeError(f"{path.name} requires macOS {minimum[1]}")
    return copied


def notices(work, destination):
    collect_common(destination, "aarch64-apple-darwin")
    for name in SOURCES:
        collect(work / name, destination / name)
    shutil.copyfile(work / "freetype/docs/FTL.TXT", destination / "freetype/FTL.TXT")
    (destination / "sources.txt").write_text(
        "Portions of this software are copyright © The FreeType Project (www.freetype.org). "
        "All rights reserved.\n\n" + "".join(f"{sha}  {url}\n" for url, sha in SOURCES.values()),
        encoding="utf-8")


def check_archive(archive, work):
    # Exercise the extracted executable bits, runtime-loaded SDL3 and paths with spaces.
    installed = work / "Portable Preview"
    run("ditto", "-x", "-k", archive, installed)
    env = dict(os.environ, PATH="/usr/bin:/bin", VACUUS_DEVUI=str(ROOT / "Content/DevUI"))
    run(installed / "vacuus", "preview", ROOT / "Content/DevUI/Northbound/northbound.rml",
        "--size", "1600x900", "--frame", "95", "--strict", "--a11y", "--expect", "equip",
        "--out", work / "check.png", env=env, cwd=work)
    run(installed / "vacuus", "preview", ROOT / "Content/DevUI/MaterialLab/lab.rml",
        "--size", "1280x720", "--frame", "95", "--strict", "--expect", "plasma",
        "--out", work / "material-lab.png", env=env, cwd=work)


def build_preview(work, sdk):
    build = work / "build/preview"
    # FreeType and libpng request zlib's private pkg-config metadata even for --cflags.
    # Xcode ships zlib's headers and linker stub without its .pc file.
    zlib = Path(output("xcrun", "--show-sdk-path").strip()) / "usr/include/zlib.h"
    version = re.search(r'#define\s+ZLIB_VERSION\s+"([^"]+)"', zlib.read_text())[1]
    (sdk / "lib/pkgconfig/zlib.pc").write_text(
        f"Name: zlib\nDescription: macOS SDK zlib\nVersion: {version}\nLibs: -lz\n")
    run("pkg-config", "--cflags", "--libs", "sdl2", "SDL2_image", "freetype2", "libpng", "json-c",
        "harfbuzz", "icu-uc")
    cargo_home = os.environ.get("CARGO_HOME", str(Path.home() / ".cargo"))
    os.environ["CARGO_ENCODED_RUSTFLAGS"] = f"--remap-path-prefix={cargo_home}=cargo"
    run("cmake", "-S", TOOLS, "-B", build, "-G", "Ninja", "-DCMAKE_BUILD_TYPE=Release",
        f'-DCMAKE_C_FLAGS="-ffile-prefix-map={ROOT}=."', f'-DCMAKE_CXX_FLAGS="-ffile-prefix-map={ROOT}=."',
        "-DVACUUS_PREVIEW_PORTABLE=ON", "-DCMAKE_IGNORE_PREFIX_PATH=/opt/homebrew;/usr/local")
    run("cmake", "--build", build, "--parallel", JOBS)
    binaries = relocate(build, sdk)
    run("ctest", "--test-dir", build, "--verbose")
    notices(work, build / "licenses")
    OUTPUT.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=OUTPUT.parent) as temp:
        archive = Path(temp) / OUTPUT.name
        with zipfile.ZipFile(archive, "w", zipfile.ZIP_DEFLATED) as bundle:
            for file in sorted([*binaries, *(build / "licenses").rglob("*")]):
                if file.is_file():
                    bundle.write(file, file.relative_to(build))
        check_archive(archive, work)
        archive.replace(OUTPUT)
    print(OUTPUT)


def main():
    if platform.system() != "Darwin" or platform.machine() != "arm64":
        raise SystemExit("Run under native arm64 Python on macOS.")
    for tool in ("pkg-config", "cmake", "ninja", "cargo", "clang++"):
        if not shutil.which(tool):
            raise SystemExit(f"Missing build tool: {tool}")
    with tempfile.TemporaryDirectory(prefix="vacuus-") as directory:
        work = Path(directory).resolve()
        sdk = work / "sdk"
        pc = f"{sdk}/lib/pkgconfig:{sdk}/share/pkgconfig"
        os.environ.update(MACOSX_DEPLOYMENT_TARGET=TARGET, PKG_CONFIG_PATH=pc,
                          PKG_CONFIG_LIBDIR=pc, CMAKE_PREFIX_PATH=str(sdk))
        dependencies(work, sdk)
        build_preview(work, sdk)


if __name__ == "__main__":
    main()
