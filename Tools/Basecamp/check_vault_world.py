#!/usr/bin/env python3
"""Exercise the vault backdrop on an SDR game viewport. Requires Pillow and NumPy."""
import argparse
from pathlib import Path
import subprocess
import tempfile

import numpy as np
from PIL import Image


def capture(editor, project, direct):
    # Run the same camera path twice. Switch the lens on opposite beats so
    # each comparison uses the same game frame, with temporal jitter off.
    commands = [
        "DisableAllScreenMessages", "r.AntiAliasingMethod 0", "r.Tonemapper.GrainQuantization 0",
        f"vacuus.GlassBackbufferSRV {int(direct)}", "vacuus.Feature vault fjord",
        "vacuus.M5Glass.Shot 2.4", "vacuus.M5Glass.Shot 3.1",
        "vacuus.Click layer 3.3", "vacuus.M5Glass.Shot 4.2", "vacuus.M5Glass.Shot 5.1",
        "vacuus.Click layer 5.5", "vacuus.Click ribbon 5.9", "vacuus.M5Glass.Shot 8.8",
        "vacuus.Click background 9", "vacuus.M5Glass.Shot 12.8",
        "vacuus.Click inspect 13", "vacuus.Click plasma 15.4",
        "vacuus.M5Glass.Shot 16.6",
    ]
    if direct:
        commands.append("vacuus.Click lens 17")
    commands += [
        "vacuus.M5Glass.Shot 18.2", "vacuus.Click lens 18.5", "vacuus.M5Glass.Shot 19.7",
        "vacuus.Click layer 20", "vacuus.M5Glass.Shot 21.2",
        "vacuus.Click layer 21.6", "vacuus.Click ribbon 22.2", "vacuus.M5Glass.Shot 24.3",
        "vacuus.Click lens 24.6", "vacuus.M5Glass.Shot 26",
        "vacuus.Click lens 26.4", "vacuus.M5Glass.Shot 27.8",
    ]
    if not direct:
        commands.append("vacuus.Click lens 28")
    commands += [
        "vacuus.Click fx 29", "vacuus.M5Glass.Shot 30.2",
        "vacuus.Click fx 30.5", "vacuus.M5Glass.Shot 31.7",
    ]
    with tempfile.TemporaryDirectory(prefix="vault-world-") as tmp:
        log = Path(tmp) / "game.log"
        subprocess.run([
            str(editor.resolve()), str(project.resolve()), "/Engine/Maps/Entry", "-game",
            "-RenderOffscreen", "-ForceRes", "-ResX=1600", "-ResY=900", "-benchmark",
            "-fps=60", "-benchmarkseconds=33", "-unattended", "-nosplash", "-nosound",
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
        if len(shots) != 15:
            raise RuntimeError(f"Expected fifteen screenshots, got {len(shots)}")
        return [np.asarray(Image.open(p).convert("RGB"), dtype=np.int16) for p in shots]


def changed(a, b):
    return np.max(np.abs(a - b), axis=2) > 24


def has_strip(frame):
    # The long edges survive every card position. Allow a pixel of rounding
    # at the two inner borders of the row in the 1600 x 900 document.
    edge = np.abs(np.diff(frame[:, 1395:1585], axis=0)).mean(axis=(1, 2))
    return all(edge[y-1:y+2].max() > 45 for y in (276, 404))


def has_reward_icons(frame):
    # With the lid hidden the row contains four full or partial SVGs. Count
    # saturated highlights inside the cards, excluding their borders and labels.
    band = frame[315:363, 685:1580]
    bright = (band.max(axis=2) > 205) & (np.ptp(band, axis=2) > 75)
    return (bright[:, 1:] & bright[:, :-1]).sum() > 2000


def verify(frames):
    first, second, exposed, later, day, night, bent, middle, last, hidden, *opened = frames
    if not all(has_strip(f) for f in (first, second, exposed, later, *opened)):
        raise RuntimeError("The UI strip should stay at the same height through opening and hiding")
    if not all(has_reward_icons(f) for f in (exposed, later)):
        raise RuntimeError("The scrolling cards lost their reward icons")
    if any(has_strip(f) for f in (day, night, bent, middle, last, hidden)):
        raise RuntimeError("UI Strip should reveal the level")
    lid = np.s_[333:387, 965:1220]
    for side in (np.s_[298:388, 655:825], np.s_[298:388, 1395:1585]):
        if changed(first[side], second[side]).mean() < .08:
            raise RuntimeError("Rewards should move on both sides of the chest")
    if changed(first[lid], second[lid]).mean() > .01 or changed(first[lid], day[lid]).mean() > .01:
        raise RuntimeError("The opaque lid must cover the moving UI")
    if changed(exposed[lid], later[lid]).mean() < .08:
        raise RuntimeError("Hide 3D should expose the moving UI beneath the lid")

    wood = np.s_[490:620, 1040:1200]
    outside = np.s_[145:650, 540:770]
    if changed(day[outside], night[outside]).mean() < .25:
        raise RuntimeError("Day and night should change the level")
    if changed(day[wood], night[wood]).mean() > .01:
        raise RuntimeError("World lighting leaked into the closed chest")
    for a, b in ((bent, middle), (middle, last)):
        if changed(a[outside], b[outside]).mean() < .02:
            raise RuntimeError("The camera should keep moving during Inspect FX")
    if changed(night[wood], hidden[wood]).mean() < .25:
        raise RuntimeError("Hide 3D should remove the chest")


def straight_border(frame):
    # This span of the top border is behind the lens, left of the lid. The cards
    # move independently of the camera, so compare the stationary border only.
    row = frame[274:280, 880:995]
    return np.abs(np.diff(row, axis=0)).mean(axis=(1, 2)).max()


def compare(normal, fallback):
    # Flip the lens twice with the strip visible. Each rendering path must
    # displace the border and restore it when the lens switches off.
    for i in (10, 11, 12):
        on, off = (fallback, normal) if i == 11 else (normal, fallback)
        if straight_border(off[i]) < 45 or straight_border(on[i]) > 25:
            raise RuntimeError(f"Reward strip should bend with the world at frame {i}")

    # Freeze the simulation but leave the camera and cards running. Compare
    # the opaque panel of the lid, away from the moving world and card edges.
    lid = np.s_[210:352, 1055:1170]
    for frames in (normal, fallback):
        if changed(frames[10][lid], frames[11][lid]).mean() < .08:
            raise RuntimeError("Niagara did not refract the wooden lid")
        if changed(frames[10][lid], frames[12][lid]).mean() > .01:
            raise RuntimeError("Toggling refraction advanced the held simulation")
        if straight_border(frames[13]) < 45 or straight_border(frames[14]) > 25:
            raise RuntimeError("Refraction should disappear with Niagara and return with the particles")

    # Frames 6 and 9 match. At 7 and 8 only one run has the lens enabled.
    # Comparing different times in one run would also measure parallax.
    # On a 1600 x 900 capture, bright sparks can reach x=855. Their positions
    # differ even between two direct reads at the same benchmark frame. Sample
    # the outer wave where it bends only the ridge. Keep the full region when
    # the chest and particles are hidden so stale pixels still fail the test.
    wave = np.s_[145:290, 805:845]
    hidden = np.s_[145:290, 805:915]
    outside = np.s_[145:650, 540:770]
    for i in (6, 7, 8, 9):
        a, b = normal[i], fallback[i]
        if changed(a[outside], b[outside]).mean() > .01:
            raise RuntimeError(f"Different camera paths or displacement outside the lens at frame {i}")
        region = hidden if i == 9 else wave
        refraction = changed(a[region], b[region])
        if i in (7, 8) and refraction.sum() < 1500:
            raise RuntimeError("Missing world refraction")
        if i in (6, 9) and refraction.mean() > .02:
            raise RuntimeError(f"Unexpected world difference at frame {i}: {refraction.sum()} of {refraction.size} pixels")


if __name__ == "__main__":
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("editor", type=Path)
    parser.add_argument("project", type=Path)
    args = parser.parse_args()
    normal, fallback = [capture(args.editor, args.project, mode) for mode in (True, False)]
    verify(normal)
    verify(fallback)
    compare(normal, fallback)
    print("Reward strip, camera, lighting and Niagara refraction of the lid, world and UI passed on both paths")
