#!/usr/bin/env python3
"""Stage optional integrations and check the nine public VaCuus archives."""
import argparse
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import tempfile
from zipfile import ZipFile, ZIP_DEFLATED

ROOT = Path(__file__).resolve().parents[1]
VERSION = json.loads((ROOT / "VaCuus.uplugin").read_text())["VersionName"]
PREFIX = f"VaCuus-{VERSION}-"
INTEGRATIONS = ("CommonUI", "GAS", "MVVM")


LAB = ("Plasma", "Holo", "Frost", "Shield", "Loot", "Liquid", "Prism")
GENERATOR = ROOT / "Tools/author_material_lab.py"
RECIPE = "docs/buyer/author_material_lab.py"
REFRACTION = ROOT / "Tools/author_preview_refraction.py"
REFRACTION_RECIPE = "docs/buyer/" + REFRACTION.name


def source_archives(directory, base):
    """Make GitHub downloads from a clean UE 5.9 package. Fab uses target-native graphs."""
    if not base or base.name != "VaCuus":
        raise ValueError("Specify --base-plugin pointing to the filtered UE 5.9 VaCuus directory")
    commit = subprocess.check_output(["git", "rev-parse", "HEAD"], cwd=ROOT, text=True).strip()
    if commit not in (base / "PACKAGE-MANIFEST.txt").read_text():
        raise ValueError("Stage the plugin from the current revision")
    info = json.loads((base / "VaCuus.uplugin").read_text())
    if info["VersionName"] != VERSION or info["EngineVersion"] != "5.9.0":
        raise ValueError("Expected the current UE 5.9 package")
    for minor in (9, 6, 7, 8):
        with tempfile.TemporaryDirectory() as work:
            folder = Path(work) / "VaCuus"
            shutil.copytree(base, folder)
            shutil.copyfile(REFRACTION, folder / REFRACTION_RECIPE)
            options = []
            if minor != 9:
                for effect in LAB:
                    (folder / f"Content/Materials/M_Lab_{effect}.uasset").unlink()
                (folder / "Content/Materials").rmdir()  # refuse to discard any other assets
                shutil.copyfile(GENERATOR, folder / RECIPE)
                plugin = folder / "VaCuus.uplugin"
                desc = json.loads(plugin.read_text())
                desc["EngineVersion"] = f"5.{minor}.0"
                for platforms in [desc["SupportedTargetPlatforms"]] + [
                    module.get("PlatformAllowList", []) for module in desc["Modules"]
                ]:
                    if "Wasm" in platforms:
                        platforms.remove("Wasm")
                plugin.write_text(json.dumps(desc, indent="\t", ensure_ascii=False) + "\n")
                options = ["--github-source"]
            manifest = folder / "PACKAGE-MANIFEST.txt"
            count = sum(p.is_file() for p in folder.rglob("*"))
            lab = "seven native graphs" if minor == 9 else f"run {RECIPE} with the target editor"
            manifest.write_text(
                f"VaCuus GitHub source package\ncommit:        {commit}\n"
                f"engine:        Unreal Engine 5.{minor}.0\n"
                f"mode:          UE 5.9 BuildPlugin source filter, target descriptor\n"
                f"Material Lab:  {lab}\nRefraction:    {REFRACTION_RECIPE}\nfiles:         {count}\n"
            )
            subprocess.run(["bash", ROOT / "Tools/fab_scan.sh", folder], check=True)
            subprocess.run(["bash", ROOT / "Tools/fab_inventory.sh", *options, folder], check=True)
            path = directory / f"{PREFIX}UE5.{minor}.zip"
            with ZipFile(path, "x", ZIP_DEFLATED) as archive:
                for file in sorted(folder.rglob("*")):
                    if file.is_file():
                        archive.write(file, file.relative_to(work))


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
                if archive.read("VaCuus/" + REFRACTION_RECIPE) != REFRACTION.read_bytes():
                    raise ValueError(f"Incorrect refraction generator in {path}")
                for item in ("Content/DevUI/Features/vault.rml", "Content/DevUI/Features/vault.mesh.json",
                             "Shaders/Public/VaCuusRefraction.ush", "Shaders/Private/VaCuusVault.ush",
                             "Shaders/Private/VaCuusVaultSurface.ush", "Shaders/Private/VaCuusFjord.ush"):
                    if not archive.getinfo("VaCuus/" + item).file_size:
                        raise ValueError(f"Empty {item} in {path}")
                recipe = "VaCuus/" + RECIPE
                lab_files = {name for name in archive.namelist() if name.startswith("VaCuus/Content/Materials/M_Lab_")}
                expected = {f"VaCuus/Content/Materials/M_Lab_{effect}.uasset" for effect in LAB}
                if recipe in archive.namelist():
                    if kind == "UE5.9" or lab_files or archive.read(recipe) != GENERATOR.read_bytes():
                        raise ValueError(f"Incorrect Material Lab source package in {path}")
                elif lab_files != expected:
                    raise ValueError(f"Missing Material Lab assets in {path}")
                if ("Wasm" in descriptor["SupportedTargetPlatforms"]) != (kind == "UE5.9"):
                    raise ValueError(f"Unexpected Wasm support in {path}")
            elif kind in INTEGRATIONS:
                archive.getinfo(f"{root}/{root}.uplugin")
        hashes.append(f"{hashlib.sha256(path.read_bytes()).hexdigest()}  {path.name}")
    print("\n".join(hashes))


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("action", choices=("source", "integrations", "verify"))
    parser.add_argument("directory", type=Path)
    parser.add_argument("--base-plugin", type=Path)
    args = parser.parse_args()
    if args.action == "source":
        source_archives(args.directory, args.base_plugin)
    else:
        (package_integrations if args.action == "integrations" else check)(args.directory)
