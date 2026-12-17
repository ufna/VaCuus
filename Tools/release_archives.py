#!/usr/bin/env python3
"""Stage optional integrations and check the nine public VaCuus archives."""
import argparse
import hashlib
import json
from pathlib import Path
import subprocess
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
VERSION = json.loads((ROOT / "VaCuus.uplugin").read_text())["VersionName"]
PREFIX = f"VaCuus-{VERSION}-"
INTEGRATIONS = ("CommonUI", "GAS", "MVVM")


def package_integrations(directory):
    for name in INTEGRATIONS:
        folder = "VaCuus" + name
        tracked = subprocess.check_output(
            ["git", "ls-files", "-z", "--", folder], cwd=ROOT / "Integrations"
        ).decode().split("\0")
        if f"{folder}/{folder}.uplugin" not in tracked:
            raise ValueError(f"No descriptor for {folder}")
        with ZipFile(directory / f"{PREFIX}{name}.zip", "x", ZIP_DEFLATED) as archive:
            for path in filter(None, tracked):
                archive.write(ROOT / "Integrations" / path, path)
            archive.write(ROOT / "LICENSE.md", folder + "/LICENSE.md")


def normalized(data):
    # Git on Windows checks out the same notices with CRLF line endings.
    return data.replace(b"\r\n", b"\n")


def check(directory):
    license_text = normalized((ROOT / "LICENSE.md").read_bytes())
    notices = normalized((ROOT / "THIRD-PARTY-NOTICES.md").read_bytes())
    if not license_text.startswith(b"MIT License\n"):
        raise ValueError("Expected the MIT license at the repository root")
    roots = {f"UE5.{v}": "VaCuus" for v in range(6, 10)}
    roots.update({name: "VaCuus" + name for name in INTEGRATIONS})
    roots.update({"Preview-Windows-x64": "licenses", "Preview-macOS-arm64": "licenses"})
    hashes = []
    for kind, root in roots.items():
        path = directory / f"{PREFIX}{kind}.zip"
        with ZipFile(path) as archive:
            if len(set(archive.namelist())) != len(archive.namelist()) or archive.testzip():
                raise ValueError(f"Corrupt or duplicate entry in {path}")
            if normalized(archive.read(root + "/LICENSE.md")) != license_text:
                raise ValueError(f"Stale license in {path}")
            if kind not in INTEGRATIONS and normalized(archive.read(root + "/THIRD-PARTY-NOTICES.md")) != notices:
                raise ValueError(f"Stale notices in {path}")
            if kind.startswith("UE"):
                descriptor = json.loads(archive.read("VaCuus/VaCuus.uplugin"))
                if descriptor["VersionName"] != VERSION or descriptor["EngineVersion"] != kind[2:] + ".0":
                    raise ValueError(f"Incorrect version in {path}")
            elif kind in INTEGRATIONS:
                archive.getinfo(f"{root}/{root}.uplugin")
        hashes.append(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}")
    print("\n".join(hashes))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("integrations", "verify"))
    parser.add_argument("directory", type=Path)
    args = parser.parse_args()
    (package_integrations if args.action == "integrations" else check)(args.directory)
