"""Build the Pages payload from the UE 5.9 Shipping archive, after check_stage.py."""
import argparse
import gzip
import hashlib
import json
from pathlib import Path
import shutil
import subprocess
import sys
import tempfile
import zipfile


def package(engine, stage, output):
    checker = engine / "Engine/Platforms/Wasm/Build/Tools/deploy/check_stage.py"
    index = (stage / "index.html").read_text()
    cache = json.loads((stage / "wasm-cache.json").read_text())
    modules = [e["url"] for e in cache if e["url"].endswith(".wasm")]
    if len(modules) != 1 or not modules[0].endswith("-Wasm-Shipping.wasm"):
        raise ValueError("Only a Shipping game may be published")
    if ('name="ue-sw-isolation" content="1"' not in index or
            'name="ue-query-args" content="off"' not in index or "-ExecCmds" in index):
        raise ValueError("Enable worker isolation and disable console arguments")
    manifest = json.loads((stage / "wasm-manifest.json").read_text())
    sets = {e["url"]: e["set"] for e in cache if "set" in e}
    if (set(sets.values()) != {"bc", "astc"} or
            sets != {e["url"]: e["set"] for e in manifest if "set" in e} or
            'name="ue-texture-sets" content="bc=texture-compression-bc;astc=texture-compression-astc"' not in index):
        raise ValueError("Publish matching BC and ASTC texture sets")
    # UAT leaves its texture merge recipe alongside the stage. It isn't a runtime file.
    with tempfile.TemporaryDirectory() as work:
        public = Path(work) / "Wasm"
        shutil.copytree(stage, public, symlinks=True, ignore=shutil.ignore_patterns("wasm-texture-sets.json"))
        (public.parent / "Wasm-Debug").symlink_to(stage.with_name(stage.name + "-Debug"), target_is_directory=True)
        subprocess.run([sys.executable, str(checker), str(public)], check=True)

    # Pages has no configurable Content-Encoding. Use UE's parts transport for the
    # large executable and inflate the stream before the worker verifies its SHA-1.
    worker = (stage / "sw.js").read_text()
    hook = "bodies.push(response.body);"
    if worker.count(hook) != 1:
        raise ValueError("Recheck the engine worker's parts reader before packaging")
    worker = worker.replace(hook, """bodies.push(part.gzip
      ? response.body.pipeThrough(new DecompressionStream('gzip'))
      : response.body);""")
    files = {"index.html", "UECommandLine.txt", "NOTICES.txt", "wasm-manifest.json", "wasm-tiers.json"}
    files.update(p.name for p in stage.glob("wasm-*.js"))
    with zipfile.ZipFile(output, "w", zipfile.ZIP_DEFLATED) as archive:
        for entry in cache:
            key = entry["url"]
            path = (stage / key).resolve(strict=True)
            if path.relative_to(stage).as_posix() != key or entry.get("parts"):
                raise ValueError(f"Unexpected cache path or layout for {key}")
            entry["br"] = 0
            if key == modules[0]:
                module = path.read_bytes()
                if b"ue-game-ready" not in module:
                    raise ValueError("Rebuild with the Expedition menu ready signal")
                data = gzip.compress(module, compresslevel=6, mtime=0)
                url = key + ".gzip.bin"
                entry["parts"] = [{"url": url, "size": len(data), "gzip": True,
                                   "sha1": hashlib.sha1(data).hexdigest()}]
                archive.writestr("play/" + url, data, zipfile.ZIP_STORED)
            else:
                files.add(key)
        for key in sorted(files):
            path = stage / key
            if path.is_symlink() or path.stat().st_size >= 100 * 1024**2:
                raise ValueError("Not a public Pages asset: " + key)
            archive.write(path, "play/" + key)
        archive.writestr("play/sw.js", worker)
        archive.writestr("play/wasm-cache.json", json.dumps(cache))
        print(f"Public game size: {sum(f.file_size for f in archive.infolist()) / 1e6:.1f} MB")
        for tier in sorted(set(sets.values())):
            size = sum(f.file_size for f in archive.infolist() if sets.get(f.filename.removeprefix("play/"), tier) == tier)
            print(f"{tier} assets across renderers: {size / 1e6:.1f} MB")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path)
    parser.add_argument("stage", type=Path)
    args = parser.parse_args()
    output = Path(__file__).resolve().parents[1] / "expedition.zip"
    with tempfile.TemporaryDirectory(dir=output.parent) as tmp:
        payload = Path(tmp) / output.name
        package(args.engine.resolve(), args.stage.resolve(), payload)
        payload.replace(output)
