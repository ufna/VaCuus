#!/usr/bin/env bash
# Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
# Run from a real project-local plugin checkout. Build and verify the same files.
set -euo pipefail

plugin=$(cd "$(dirname "$0")/.." && pwd -P)
root=$(cd "$plugin/../.." && pwd -P)
engine=$(realpath "${UE_ROOT:?Set UE_ROOT to the Unreal checkout or installation}")
project=$(realpath "${UE_PROJECT:?Set UE_PROJECT to the .uproject}")
target=$(basename "$project" .uproject)
[[ -f "$project" && "$project" == "$root/$target.uproject" && "$plugin" == "$root/Plugins/VaCuus" ]] || {
    echo 'Use a checkout in <project>/Plugins/VaCuus beside the selected host project.' >&2
    exit 2
}
build="$engine/Engine/Build/BatchFiles/Linux/Build.sh"
editor="$engine/Engine/Binaries/Linux/UnrealEditor-Cmd"
out=$(realpath -m "${UE_REPORTS:-$plugin/Saved/UnrealCI}")
mkdir -p "$out"
run=$(mktemp -d "$out/run.XXXXXXXX")
echo "Unreal logs and comparison images in $run"
cd "$engine"
for name in "${target}Editor" "$target"; do
    if pgrep -a -x 'UnrealEditor|UnrealEditor-Cm'; then
        echo 'Close the running editor before building the plugin.' >&2
        exit 1
    fi
    "$build" "$name" Linux Development "-project=$project" -WaitMutex 2>&1 | tee "$run/$name.log"
done

cd "$plugin"
suite() {
    local name=$1
    shift
    local log="$run/$name.log"
    setsid --wait timeout --kill-after=30s 20m "$editor" "$project" \
        -unattended -nosound -nosplash -nop4 -NoAnalytics -NoLiveCoding "$@" \
        "-abslog=$log" '-ExecCmds=Automation RunTests VaCuus; Quit' >"$run/$name.stdout" 2>&1 || {
        grep -E 'Result=\{Fail|LogAutomationController: Error:|Fatal error' "$log" | tail -40 || true
        tail -12 "$run/$name.stdout"
        return 1
    }
    local expected passed
    expected=$(sed -nE "s/.*Found ([0-9]+) automation tests based on 'VaCuus'.*/\1/p" "$log" | tail -1)
    passed=$(grep -Fc 'Test Completed. Result={Success}' "$log" || true)
    printf '%s passed %s of %s tests\n' "$name" "$passed" "${expected:-unknown}"
    [[ "$passed" -gt 0 && "$expected" == "$passed" ]]
    grep -Fq 'TEST COMPLETE. EXIT CODE: 0' "$log"
    for test in Game.InputProfile Game.Markers.Projection Js.Events.ModelChange Render.PreviewParity; do
        grep -F 'Test Completed. Result={Success}' "$log" | grep -F "Path={VaCuus.$test}" >/dev/null
    done
}
suite nullrhi -nullrhi
if [[ "${UE_VULKAN:-0}" == 1 ]]; then
    suite vulkan -vulkan -RenderOffscreen -ForceRes -ResX=1280 -ResY=720
    # Vulkan and GL can round an antialiased edge to adjacent UNORM8 values.
    # Require zero pixels beyond that single level and all scenario assertions.
    verify_view() {
        local name=$1 doc=$2 size=$3
        shift 3
        setsid --wait Intermediate/Preview/vacuus verify-engine "Content/DevUI/$doc" \
            --size "$size" --editor "$editor" --project "$project" --out "$run/$name" \
            --tolerance 1 --max-changed 0 "$@"
    }
    verify_view parity Tests/preview_parity.rml 320x180
    for scenario in drag virtual focus operations; do
        verify_view "$scenario" SummitOps/ops.rml 1600x900 --scenario "Web/apps/summit-ops/$scenario.json"
    done
fi
