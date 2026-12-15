#!/usr/bin/env python3
"""Collect the licenses used by the standalone renderer and the target's locked Rust graph."""
import argparse
import json
from pathlib import Path
import re
import shutil
import subprocess

ROOT = Path(__file__).resolve().parents[2]


def collect(source, target):
    target.mkdir(parents=True, exist_ok=True)
    found = False
    for path in source.iterdir():
        if path.name.lower().startswith(("license", "copying", "copyright", "notice", "unlicense", "ftl.")):
            if path.is_file():
                shutil.copyfile(path, target / path.name)
            elif path.is_dir():
                shutil.copytree(path, target / path.name, dirs_exist_ok=True)
            found = True
    if not found:
        raise RuntimeError(f"Missing license in {source}")


def collect_common(destination, target_triple):
    destination = Path(destination)
    destination.mkdir(parents=True, exist_ok=True)
    for path in ("LICENSE.md", "THIRD-PARTY-NOTICES.md"):
        shutil.copyfile(ROOT / path, destination / path)
    vendor = ROOT / "Source/ThirdParty"
    for name in ("RmlUi", "RmlUi/Include/RmlUi/Core/Containers", "RmlUi/Source/Debugger", "quickjs-ng",
                 "lunasvg", "lunasvg/plutovg", "rlottie"):
        collect(vendor / name, destination / name)

    # These imported components distribute their grants inside the source headers.
    for pattern in ("quickjs-ng/libunicode-table.h", "lunasvg/plutovg/source/plutovg-stb-*.h",
                    "rlottie/src/lottie/zip/*.h"):
        for header in vendor.glob(pattern):
            comments = re.findall(r"/\*.*?\*/", header.read_text(encoding="utf-8"), flags=re.DOTALL)
            grants = [c for c in comments if any(marker in c for marker in (
                "UNICODE LICENSE V3", "ALTERNATIVE A - MIT License", "Permission is hereby granted",
                "THE SOFTWARE IS PROVIDED", "free and unencumbered software"))]
            if not grants:
                raise RuntimeError(f"Missing embedded notices in {header.name}")
            path = destination / header.relative_to(vendor)
            path.parent.mkdir(parents=True, exist_ok=True)
            path.with_suffix(".txt").write_text("\n\n".join(grants), encoding="utf-8")

    metadata = json.loads(subprocess.check_output([
        "cargo", "metadata", "--locked", "--offline", "--format-version", "1",
        "--manifest-path", ROOT / "Tools/Preview/Cargo.toml", "--filter-platform", target_triple]))
    for package in metadata["packages"]:
        if package["source"]:
            target = destination / "rust" / f"{package['name']}-{package['version']}"
            collect(Path(package["manifest_path"]).parent, target)


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("destination", type=Path)
    parser.add_argument("target_triple")
    args = parser.parse_args()
    collect_common(args.destination, args.target_triple)
