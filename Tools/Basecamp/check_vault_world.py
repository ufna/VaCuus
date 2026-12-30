#!/usr/bin/env python3
"""Exercise the vault backdrop on an SDR game viewport. Requires Pillow and NumPy."""
import argparse
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from PIL import Image


def capture(editor, project, direct):
    # Freeze game motion independently of FX. Disable temporal sampling only
    # for the comparison so we can detect a lens surviving Hide 3D.
    commands = [
        "DisableAllScreenMessages", "r.AntiAliasingMethod 0", "r.Tonemapper.GrainQuantization 0",
        f"vacuus.GlassBackbufferSRV {int(direct)}", "vacuus.Feature vault fjord",
        "vacuus.Click travel 1.5", "vacuus.M5Glass.Shot 2.8",
        "vacuus.Click background 3", "vacuus.M5Glass.Shot 6.8",
        "vacuus.Click inspect 7", "vacuus.Click fx 9.1", "vacuus.Click plasma 9.4",
        "vacuus.M5Glass.Shot 10.6", "vacuus.Click lens 11", "vacuus.M5Glass.Shot 12.2",
        "vacuus.Click lens 12.5", "vacuus.M5Glass.Shot 13.7",
        "vacuus.Click layer 14", "vacuus.M5Glass.Shot 15.2",
    ]
    with tempfile.TemporaryDirectory(prefix="vault-world-") as tmp:
        log = Path(tmp) / "game.log"
        subprocess.run([
            str(editor.resolve()), str(project.resolve()), "/Engine/Maps/Entry", "-game",
            "-RenderOffscreen", "-ForceRes", "-ResX=1600", "-ResY=900", "-benchmark",
            "-fps=60", "-benchmarkseconds=16", "-unattended", "-nosplash", "-nosound",
            "-nosaveconfig", "-NoAutoSave", "-NoAnalytics", "-NoP4", "-NoLiveCoding",
            "-NoAssetRegistryCacheWrite", "-SaveToUserDir", "-stdout",
            "-ini:EditorPerProjectUserSettings:[/Script/ModelContextProtocol.ModelContextProtocolSettings]:bAutoStartServer=False",
            f"-UserDir={tmp}", f"-AbsLog={log}", "-ExecCmds=" + ",".join(commands),
        ], check=True, timeout=180, stdout=subprocess.DEVNULL)
        text = log.read_text(errors="replace")
        for line in text.splitlines():
            if "Exp-GLASS-BACKBUFFER-SRV:" in line:
                print(line)
            if "Ensure condition failed" in line or "Error: " in line:
                raise RuntimeError(line)
        if "through a bounded copy pass" not in text and not (direct and "DIRECTLY as an SRV" in text):
            raise RuntimeError("Missing or unexpected backdrop path")
        shots = sorted(Path(tmp).rglob("ScreenShot*.png"))
        if len(shots) != 6:
            raise RuntimeError(f"Expected six screenshots, got {len(shots)}")
        return [np.asarray(Image.open(p).convert("RGB"), dtype=np.int16) for p in shots]


def changed(a, b):
    return np.max(np.abs(a - b), axis=2) > 24


def verify(frames):
    day, night, bent, flat, restored, hidden = frames
    # Regions in the 1600 x 900 document. Exclude controls and their highlights.
    # The closed lid enters the frame at y=300. Compare the exposed sky above it.
    shell = np.s_[145:290, 850:1035]
    wood = np.s_[490:620, 1040:1200]
    outside = np.s_[145:650, 540:770]
    if changed(day[outside], night[outside]).mean() < .25:
        raise RuntimeError("Day and night should change the level")
    if changed(day[wood], night[wood]).mean() > .01:
        raise RuntimeError("World lighting leaked into the closed chest")
    if changed(bent[shell], flat[shell]).sum() < 1500:
        raise RuntimeError("Missing world refraction")
    if changed(bent[outside], flat[outside]).mean() > .01:
        raise RuntimeError("Camera moved or pixels outside the lens were displaced")
    if changed(bent[shell], restored[shell]).mean() > .02:
        raise RuntimeError("Lens did not return to the same pose")
    if changed(night[shell], hidden[shell]).mean() > .02 or changed(night[wood], hidden[wood]).mean() < .25:
        raise RuntimeError("Hide 3D should remove the chest and restore the world behind the lens")
    return bent[shell]


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("editor", type=Path)
    parser.add_argument("project", type=Path)
    args = parser.parse_args()
    normal, fallback = [verify(capture(args.editor, args.project, mode)) for mode in (True, False)]
    if changed(normal, fallback).mean() > .02:
        raise RuntimeError("Forcing the bounded copy changed the refracted view")
    print("Vault world lighting, refraction, layer removal and fallback passed")
