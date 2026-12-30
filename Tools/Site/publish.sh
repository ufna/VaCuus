#!/usr/bin/env bash
# Installed outside Git by the operator. Only the dedicated system user runs this.
set -euo pipefail
[[ $(id -un) == vacuus-site && $HOME == /var/lib/vacuus-site ]]
root=/var/www/vacuus.ufna.dev
repo=https://github.com/ufna/VaCuus.git
inputs=(site docs/buyer Web/apps/northbound/src/expedition.ts Tools/Benchmark/measurements.json)
export GIT_LFS_SKIP_SMUDGE=1 GIT_TERMINAL_PROMPT=0
cd "$HOME"
exec 9>publish.lock
flock -n 9 || exit 0
if [[ ! -d source/.git ]]; then
    git clone --quiet --single-branch --no-tags --no-checkout --filter=blob:none -b master "$repo" source
fi
cd source
git fetch -q origin master
revision=$(git rev-parse origin/master)
current=$(readlink "$root/live/current" || true)
previous=$(basename "$current")
if [[ -f $root/live/current/index.html && $previous =~ ^[0-9a-f]{40}$ ]] &&
    git diff --quiet "$previous" "$revision" -- "${inputs[@]}"; then
    echo "Site unchanged at $previous"
    exit 0
fi

# This checkout belongs to the publisher. Discard its ignored outputs including
# obsolete media before restoring the selected revision.
git sparse-checkout set --no-cone '/site/' '/docs/buyer/' \
    '/Web/apps/northbound/src/expedition.ts' '/Tools/Benchmark/measurements.json'
git checkout --quiet --detach --force "$revision"
git clean -qfdx -- site/
cd site
# Hydrate from the local read-only store, even while public DNS caches expire.
while read -r hash path; do
    [[ $hash =~ ^[0-9a-f]{64}$ && $path =~ ^(expedition\.zip|public/northbound/[a-z0-9-]+\.mp4)$ ]]
    cp -- "$root/media/$hash.${path##*.}" "$path"
done < media.sha256
sha256sum --check --quiet media.sha256
mkdir -p "$HOME/bin"
printf '#!/bin/sh\nexec corepack npm@10.9.8 "$@"\n' >"$HOME/bin/npm"
chmod 755 "$HOME/bin/npm"
export PATH="$HOME/bin:$PATH"
npm ci --no-fund --no-audit --ignore-scripts
npm run build
cd .vitepress/dist
for path in index.html 404.html docs/setup.html showcase.html support.html play/index.html play/sw.js play/wasm-cache.json; do
    test -s "$path"
done
test -z "$(find . -type l -print -quit)"
if grep -rIl '^version https://git-lfs.github.com/spec/v1' .; then
    echo 'Refusing to publish LFS pointers' >&2
    exit 1
fi

# Keep earlier releases available for rollback and reuse unchanged game files.
staging=$(mktemp -d "$root/releases/.build.XXXXXXXX")
trap 'rm -rf -- "$staging"' EXIT
reuse=()
if [[ -d $root/live/current ]]; then reuse=(--link-dest="$root/live/current"); fi
rsync -rc --chmod=D755,F644 "${reuse[@]}" ./ "$staging/"
chmod 755 "$staging"
target="$root/releases/$revision"
if [[ ! -d $target ]]; then mv -T "$staging" "$target"; fi

switch_release() {
    ln -sfn "$1" "$root/live/next"
    mv -Tf "$root/live/next" "$root/live/current"
}
switch_release "../releases/$revision"
for path in / /docs/setup /showcase /support /play/ /play/sw.js /northbound/aurora-vault.mp4; do
    if ! curl --noproxy '*' -fsSI --max-time 10 --resolve vacuus.ufna.dev:443:127.0.0.1 \
        "https://vacuus.ufna.dev$path" >/dev/null; then
        if [[ -n $current ]]; then switch_release "$current"; fi
        echo "Failed smoke check for $path" >&2
        exit 1
    fi
done
echo "Published $revision (previous release $previous)"
