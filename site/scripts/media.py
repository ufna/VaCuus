"""Fetch public site inputs by SHA-256 without Git LFS. Never overwrite local edits."""
import argparse
import hashlib
from pathlib import Path
import re
import shutil
import tempfile
from urllib.request import urlopen

SITE = Path(__file__).resolve().parents[1]
MANIFEST = SITE / "media.sha256"
ORIGIN = "https://vacuus.ufna.dev/media/"


def digest(path):
    h = hashlib.sha256()
    with path.open("rb") as f:
        for chunk in iter(lambda: f.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def valid(name):
    if not re.fullmatch(r"expedition\.zip|public/northbound/[a-z0-9-]+\.mp4", name):
        raise ValueError(f"Unexpected media path {name!r}")
    return name


def fetch(path, expected):
    if path.exists():
        if digest(path) != expected:
            raise ValueError(f"{path} differs from media.sha256. Move it aside to fetch the pinned copy or use --pin for an intentional replacement.")
        return
    path.parent.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=path.parent) as tmp:
        target = Path(tmp) / "download"
        print(f"Fetching {path.name}", flush=True)
        with urlopen(ORIGIN + expected + path.suffix, timeout=120) as response, target.open("wb") as out:
            shutil.copyfileobj(response, out, length=1024 * 1024)
        if digest(target) != expected:
            raise ValueError(f"Wrong SHA-256 for {path.name}")
        target.replace(path)


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group()
    mode.add_argument("--videos", action="store_true", help="Skip the UE game for VitePress dev")
    mode.add_argument("--pin", nargs="+", metavar="PATH", help="Record new or replaced files relative to site/")
    args = parser.parse_args()
    hashes = {}
    for line in MANIFEST.read_text().splitlines():
        checksum, name = line.split("  ")
        if name in hashes or not re.fullmatch("[a-f0-9]{64}", checksum):
            raise ValueError(f"Bad media entry {line}")
        hashes[valid(name)] = checksum
    if args.pin:
        for name in args.pin:
            path = SITE / valid(name)
            with path.open("rb") as f:
                header = f.read(12)
            if not (header.startswith(b"PK\x03\x04") if path.suffix == ".zip" else header[4:8] == b"ftyp"):
                raise ValueError(f"Expected a real {path.suffix} file at {path}")
            hashes[name] = digest(path)
        MANIFEST.write_text("".join(f"{h}  {name}\n" for name, h in sorted(hashes.items())))
        return
    for name, checksum in hashes.items():
        if not args.videos or name.endswith(".mp4"):
            fetch(SITE / name, checksum)
    for path in (SITE / "public").rglob("*.mp4"):
        if path.relative_to(SITE).as_posix() not in hashes:
            raise ValueError(f"Unpinned video {path}")


if __name__ == "__main__":
    main()
