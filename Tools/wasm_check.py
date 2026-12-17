#!/usr/bin/env python3
"""Check a UE 5.9 Wasm Development stage that opens Northbound Expedition.

Run with Python and Playwright installed. See docs/buyer/setup.md for the
stage settings. The engine's webrun harness supplies the server and browser.
"""

import argparse
import json
from pathlib import Path
import re
import subprocess
import sys
import tempfile


# Drive Slate through a browser click, then address controls by RML id.
# An absent control is reported asynchronously. Leave time for the last
# reply and for the engine to tear down QuickJS before checking the log.
STEPS = [
    "2:shot=title", "3:click=330,670", "5:shot=crew",
    "5.2:exec=vacuus.Click rotate-right", "6:shot=turned",
    "6.5:exec=vacuus.Click tab-chart", "8:exec=vacuus.Click map-peak",
    "9:shot=map", "10:exec=vacuus.Click tab-crew", "12:exec=vacuus.Click launch",
    "14:key=Space", "15:shot=crossing", "17:key=Space", "20:key=Space",
    "24:shot=results", "25:exec=vacuus.Click retry", "27:exec=vacuus.TextureStats",
]
FIXTURE = {
    "args": "-log {harness} {time_origin} {frame_log} {marker_log} {exit_after_ready:30}",
    "page": ["--input-anchor", "READY", "--input", ";".join(STEPS)],
    "stop_after_ready": 40, "stop_after": 0, "timeout": 180,
    "expect": {"ready": True}, "frames": False, "net": "300mbit",
}


def verify(folder, tier):
    result = json.loads((folder / "result.json").read_text(encoding="utf-8"))
    log = (folder / "console.log").read_text(encoding="utf-8", errors="replace")
    if not result["pass"] or result["tier"]["ran"] != tier or result["counters"]["webgpu_errors"]:
        raise RuntimeError(f"WebGPU boot failed, see {folder / 'result.json'}")
    error = re.search(r"UE_RUN ERROR.*|Ensure condition failed:.*|LogVaCuus\w*: (?:Error|Fatal):.*|js_free_rt:.*", log)
    if error:
        raise RuntimeError(error.group())
    # UE can reach READY without loading the plugin or mounting its document.
    if "Expedition party preview: 3D" not in log:
        raise RuntimeError("Expedition started without the live 3D party")
    if not re.search(r"vacuus\.TextureStats: [1-9]\d* texture\(s\) resident across [1-9]", log):
        raise RuntimeError("No textures resident in the VaCuus renderer")
    if "WasmPage: exec vacuus.Click retry" not in log or "UE_RUN DONE 0" not in log:
        raise RuntimeError("The results action or the clean exit is missing")
    for step in STEPS:
        if ":shot=" in step and not (folder / (step.split("=")[1] + ".png")).is_file():
            raise RuntimeError(f"Missing capture for {step}")
    print(f"{tier} READY {result['markers_s']['ready']} s / {result['bytes']['before_ready']} bytes / {folder}")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("engine", type=Path, help="directory containing Engine/")
    parser.add_argument("archive", type=Path, help="archive containing Wasm/")
    args = parser.parse_args()
    harness = args.engine.resolve() / "Engine/Platforms/Wasm/Build/Tools/web/webrun.py"
    archive = args.archive.resolve()
    with tempfile.TemporaryDirectory() as work:
        fixture = Path(work) / "expedition.json"
        fixture.write_text(json.dumps({"fixtures": {"expedition": FIXTURE}}), encoding="utf-8")
        for tier in ("forward", "deferred"):
            folder = archive / "checks" / ("expedition-" + tier)
            subprocess.run([
                sys.executable, str(harness), "run", "--stage", str(archive / "Wasm"),
                "--fixtures", str(fixture), "--fixture", "expedition",
                "--query", "tier=" + tier, "--expect-tier", tier, "--out", str(folder),
            ], check=True)
            verify(folder, tier)


if __name__ == "__main__":
    main()
