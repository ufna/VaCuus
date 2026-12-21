#!/usr/bin/env bash
# Build the sample packages with a target editor, without compiling the native plugin.
# The content-only project uses the real mount point so graph references survive staging.
set -euo pipefail

engine=${1:?expected engine root}
out=${2:?expected new output directory}
[ ! -e "$out" ] || { echo "Output already exists: $out" >&2; exit 1; }
case "$(uname -s)" in
    Linux) editor="$engine/Engine/Binaries/Linux/UnrealEditor-Cmd" ;;
    Darwin) editor="$engine/Engine/Binaries/Mac/UnrealEditor-Cmd" ;;
    *) echo "Use a Linux or macOS packaging host" >&2; exit 1 ;;
esac
script="$(cd "$(dirname "$0")" && pwd)/author_material_lab.py"
project="$(mktemp -d "${TMPDIR:-/tmp}/vacuus-materials-XXXXXX")"
trap 'rm -rf "$project"' EXIT
project="$(cd "$project" && pwd)"
plugin="$project/Plugins/VaCuus"
mkdir -p "$plugin/Content" "$project/Content" "$project/Config"
cat > "$plugin/VaCuus.uplugin" <<'JSON'
{"FileVersion":3,"Version":1,"VersionName":"1","FriendlyName":"VaCuus","CanContainContent":true}
JSON
cat > "$project/AuthorLab.uproject" <<'JSON'
{"FileVersion":3,"Plugins":[{"Name":"VaCuus","Enabled":true},{"Name":"PythonScriptPlugin","Enabled":true}]}
JSON

"$editor" "$project/AuthorLab.uproject" -run=pythonscript -script="$script" -unattended -nullrhi -nosplash -nop4
for effect in Plasma Holo Frost Shield Loot Liquid Prism; do
    test -s "$plugin/Content/Materials/M_Lab_$effect.uasset"
done
mkdir "$out"
cp -f "$plugin"/Content/Materials/M_Lab_*.uasset "$out/"
