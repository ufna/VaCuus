"""Generate Expedition's silent eight-second sky loop using NumPy and FFmpeg."""

from pathlib import Path
import math
import subprocess

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
W, H, RATE = 1280, 720, 24
OUT = ROOT / "Content/Movies/expedition-sky.webm"
BACKGROUND = ROOT / "Content/DevUI/Northbound/summit.png"


def render():
    # Keep the summit still. The broad auroral curtain and the snow have distinct
    # periods, but every path closes over the same eight seconds.
    rng = np.random.default_rng(42)
    flakes = rng.random((220, 5))
    y, x = np.indices((185, W), dtype=np.float32)
    pixels = np.zeros((H, W, 4), dtype=np.uint8)
    for i in range(8 * RATE):
        seconds = i / (8 * RATE)
        angle = math.tau * seconds
        pixels.fill(0)
        wave = np.sin(.017 * x + angle) + .4 * np.cos(.039 * x - 2 * angle)
        center = 127 - (x - 470) * .26 + 8 * wave + 7 * np.sin(.026 * x - angle + .009 * y)
        rays = .55 + .3 * np.sin(.099 * x + .012 * y + wave + angle) + .15 * np.cos(.22 * x - 3 * angle)
        ribbon = np.exp(-np.abs(y - center) / np.where(y < center, 42, 8))
        ribbon *= np.clip((x - 434) / 115, 0, 1) * np.clip((185 - y) / 50, 0, 1)
        pixels[:185, :, :3] = (87, 255, 227)
        pixels[:185, :, 3] = (ribbon * rays * 151).astype(np.uint8)
        for u, v, s, phase, speed in flakes:
            t = math.tau * phase
            # A sloping fall with slow lateral gusts and a small near field.
            cx = (u + seconds + .026 * math.cos(angle + t)) % 1 * W
            cy = (v + seconds * (1 + int(speed * 2)) + .014 * math.sin(angle * 2 + t)) % 1 * H
            size = .64 + 1.65 * s**4
            j, k = round(cx), round(cy)
            if 5 <= j < W - 5 and 5 <= k < H - 5:
                yy, xx = np.ogrid[k-4:k+5, j-4:j+5]
                alpha = np.exp(-((xx-cx)**2 + (yy-cy)**2) / size**2)
                alpha *= (130 + 64 * math.cos(2 * angle + t)) * min(1., (W-cx)/32, cx/32, (H-cy)/32, cy/32)
                area = pixels[k-4:k+5, j-4:j+5]
                mask = alpha > area[:, :, 3]
                area[mask, :3] = (223, 247, 255)
                area[mask, 3] = alpha[mask].astype(np.uint8)
        yield pixels


if __name__ == "__main__":
    OUT.parent.mkdir(exist_ok=True, parents=True)
    command = [
        "ffmpeg", "-v", "error", "-y", "-loop", "1", "-framerate", str(RATE), "-i", str(BACKGROUND),
        "-f", "rawvideo", "-pix_fmt", "rgba", "-s", f"{W}x{H}", "-r", str(RATE), "-i", "-",
        "-filter_complex", f"[0]scale={W}:{H}:flags=lanczos,setsar=1[sky];[sky][1]overlay=shortest=1",
        "-c:v", "libvpx", "-crf", "10", "-b:v", "1400k", "-g", str(4*RATE),
        "-pix_fmt", "yuv420p", "-threads", "4", "-an", str(OUT),
    ]
    with subprocess.Popen(command, stdin=subprocess.PIPE) as encoder:
        for frame in render():
            encoder.stdin.write(frame.tobytes())
        encoder.stdin.close()
        if encoder.wait() != 0:
            raise RuntimeError("The VP8 encoder failed")
