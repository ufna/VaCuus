#!/usr/bin/env bash
# Upload only the public, pinned objects. Configure an SSH alias for hgdev-www.
set -euo pipefail
cd "$(dirname "$0")/../../site"
host=${1:-hgdev-www}
[[ $host =~ ^[a-zA-Z0-9][a-zA-Z0-9@._-]*$ ]]
python3 scripts/media.py
tmp=$(mktemp -d)
trap 'rm -rf -- "$tmp"' EXIT
mkdir "$tmp/objects"
while read -r hash path; do
    object="$hash.${path##*.}"
    ln -sf "$(realpath "$path")" "$tmp/objects/$object"
    printf '%s  %s\n' "$hash" "$object" >> "$tmp/checksums"
done < media.sha256
store=/var/www/vacuus.ufna.dev/media
transport=(ssh -o BatchMode=yes -o StrictHostKeyChecking=yes)
rsync -rL --ignore-existing --chmod=D755,F644 --rsync-path='sudo -n -u web rsync' \
    -e "${transport[*]}" "$tmp/objects/" "$host:$store/"
"${transport[@]}" "$host" "cd $store && sha256sum -c -" < "$tmp/checksums"
