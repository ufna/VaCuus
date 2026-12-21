#!/usr/bin/env bash
# Run in MSYS2 UCRT64 after building Tools/Preview. Keep the system GPU driver and FFmpeg external.
set -euo pipefail
export LC_ALL=C
build=Intermediate/Preview
out=$build/portable
if [[ -e "$out" ]]; then echo "Move $out aside before staging a new build." >&2; exit 1; fi
mkdir -p "$out/licenses"
cp -f "$build"/{vacuus,vacuus-preview}.exe "$out/"
python Tools/Preview/preview_licenses.py "$out/licenses" x86_64-pc-windows-msvc
declare -A packages
copy_imports() {
    local file=$1 dest=$2 dep pkg
    while read -r dep; do
        [[ -f /ucrt64/bin/$dep && ! -f $dest/$dep ]] || continue
        cp -f "/ucrt64/bin/$dep" "$dest/"
        if [[ $dest == "$out" ]]; then
            pkg=$(pacman -Qqo "/ucrt64/bin/$dep")
            packages[$pkg]=1
        fi
        copy_imports "/ucrt64/bin/$dep" "$dest"
    done < <(objdump -p "$file" | awk '/DLL Name:/ {print $3}' | tr -d '\r')
}
echo "Collecting runtime libraries"
copy_imports "$out/vacuus-preview.exe" "$out"
# SDL2 compatibility opens SDL3 dynamically, so objdump cannot see this edge.
cp -f /ucrt64/bin/SDL3.dll "$out/"
packages[$(pacman -Qqo /ucrt64/bin/SDL3.dll)]=1
copy_imports /ucrt64/bin/SDL3.dll "$out"
ls -1 "$out"
echo "Collecting MSYS2 licenses"
for pkg in "${!packages[@]}"; do
    pacman -Qi "$pkg" | grep -E '^(Name|Version|URL|Licenses) ' >> "$out/licenses/packages.txt"
    while read -r path; do
        [[ -f "$path" ]] || continue
        target="$out/licenses/msys2/${path#/ucrt64/share/licenses/}"
        mkdir -p "$(dirname "$target")"
        cp -f "$path" "$target"
    done < <(pacman -Qlq "$pkg" | grep '/share/licenses/')
done

# Supply Mesa only to the CI smoke test. Keep its extra DLLs away from the artifact.
if [[ ${GALLIUM_DRIVER:-} == llvmpipe ]]; then
    check=$(mktemp -d)
    trap 'rm -rf "$check"' EXIT
    cp -f "$out"/*.{exe,dll} /ucrt64/bin/{opengl32,libgallium_wgl}.dll "$check/"
    copy_imports "$check/opengl32.dll" "$check"
    copy_imports "$check/libgallium_wgl.dll" "$check"
    export VACUUS_DEVUI="$(cygpath -m "$PWD/Content/DevUI")"
else
    check=$out
fi
echo "Checking staged renderer using the system PATH"
PATH=/c/Windows/System32:/c/Windows "$check/vacuus.exe" preview Content/DevUI/Northbound/northbound.rml \
    --a11y --strict --frame 95 --expect equip --out "$build/check.png"
PATH=/c/Windows/System32:/c/Windows "$check/vacuus.exe" preview Content/DevUI/RadioLog/radio.rml \
    --a11y --strict --input-device gamepad --frame 95 --expect radio-key --out "$build/radio.png"
PATH=/c/Windows/System32:/c/Windows "$check/vacuus.exe" preview Content/DevUI/MaterialLab/lab.rml \
    --size 1280x720 --frame 95 --strict --expect plasma --out "$build/material-lab.png"
