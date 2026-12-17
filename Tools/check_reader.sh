#!/usr/bin/env bash
# Copyright 2026 Vladimir Alyamkin. SPDX-License-Identifier: MIT
# Explicitly invoked on a licensed development machine. Never changes the game project's plugin list.
set -euo pipefail
plugin=$(cd "$(dirname "$0")/.." && pwd -P)
engine=$(realpath "${UE_ROOT:?Set UE_ROOT to the Unreal installation}")
host=$(mktemp -d "${TMPDIR:-/tmp}/vacuus-reader.XXXXXXXX")
trap 'rm -rf -- "$host"' EXIT
mkdir -p "$host/tmp"
export TMPDIR="$host/tmp"
cp -rf "$plugin/Tools/ReaderProbe/"* "$host/"
mkdir -p "$host/Plugins/VaCuus" "$plugin/Saved"
cp -rf "$plugin"/{Config,Content,Resources,Shaders,Source,VaCuus.uplugin} "$host/Plugins/VaCuus/"
project="$host/ReaderProbe.uproject"
cd "$engine"
"$engine/Engine/Build/BatchFiles/Linux/Build.sh" ReaderProbeEditor Linux Development "-project=$project" -WaitMutex
log="$plugin/Saved/ReaderProbe.log"
setsid --wait timeout --kill-after=30s 5m "$engine/Engine/Binaries/Linux/UnrealEditor-Cmd" "$project" \
    -unattended -nosound -nosplash -nop4 -NoAnalytics -NoLiveCoding -nullrhi -culture=en \
    "-abslog=$log" '-ExecCmds=Automation RunTests VaCuus.Reader.Announcements; Quit' </dev/null
grep -F 'Test Completed. Result={Success}' "$log" | grep -F 'Path={VaCuus.Reader.Announcements}'
grep -F 'ScreenReader [' "$log"
