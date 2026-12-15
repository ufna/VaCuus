#!/usr/bin/env bash
# Makes the README's raster images out of the site's headless captures (VaCuus-gmv.2).
#
#     bash Tools/gen_readme_shots.sh                          # needs TINYPNG_API_KEY in .env
#     ENV_FILE=/path/to/.env bash Tools/gen_readme_shots.sh   # from a worktree, which has none
#
# Writes docs/marketing/readme/{refhud,m2demo,world,glass,deco,vectors,material-box}.webp.
#
# WHY WEBP. README.md links its images by relative path, so they are fetched out of the
# repository on every view. *.png is a Git LFS pattern (.gitattributes) and LFS objects are
# billed per download; *.webp is not, so these stay ordinary small blobs -- 1.1 MB of PNG
# became 0.21 MB (measured 2026-10-12). Compress each WebP through TinyPNG
# before publishing (docs/dev/site-images.md).
#
# The artwork extends across every frame. Prefer raw captures if available.
set -euo pipefail
cd "$(dirname "$0")/.."

# shellcheck disable=SC1090
source "${ENV_FILE:-.env}"
: "${TINYPNG_API_KEY:?TINYPNG_API_KEY is not set -- see docs/dev/site-images.md}"

SRC=${SHOTS_DIR:-site/public/shots}
OUT=docs/marketing/readme
TMP=$(mktemp -d)
trap 'rm -rf "$TMP"' EXIT
mkdir -p "$OUT"

for name in refhud m2demo world glass deco vectors material-box; do
  magick "$SRC/$name.png" -strip -quality 96 "$TMP/$name.webp"
  loc=$(curl -fsS -D - -o /dev/null --user "api:$TINYPNG_API_KEY" \
        --data-binary @"$TMP/$name.webp" https://api.tinify.com/shrink \
        | tr -d '\r' | awk 'tolower($1)=="location:" {print $2}')
  [[ "$loc" == https://api.tinify.com/* ]]
  curl -fsS --user "api:$TINYPNG_API_KEY" "$loc" -o "$TMP/$name-compressed.webp"
  [[ $(magick identify -format '%m:%wx%h' "$TMP/$name-compressed.webp") == WEBP:1920x1080 ]]
  cp -f "$TMP/$name-compressed.webp" "$OUT/$name.webp"
  echo "$name.webp  $(stat -c %s "$OUT/$name.webp") bytes"
done
