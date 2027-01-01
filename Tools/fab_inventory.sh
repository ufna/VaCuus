#!/usr/bin/env bash
# Tools/fab_inventory.sh — the enumerated inventory checklist for a
# `RunUAT BuildPlugin -Package=<dir>` output (M6 spec §2(e), plan 6.3). Committed so
# the dry-run doc's "34/34 PASS" is reproducible, not a prose claim (M6 review
# round 1): every expectation is a line here, and the count is whatever this script
# prints.
#
#   bash Tools/fab_inventory.sh <package-dir>
#
# Non-existence rows are as load-bearing as existence rows: each `absent` encodes a
# FilterPlugin decision or a repo-only guarantee whose silent failure would ship the
# wrong tree. Reasons live beside the rows; the fuller story is
# docs/research/m6-api-notes/buildplugin-fab-dryrun.md §§1,7.
#
# RUN THE GATES *BEFORE* ANY PROJECT IS BUILT AGAINST THE PACKAGE, and against a package
# produced from a CLEAN CLONE. Both halves are load-bearing:
#   - Dropping the package into a project's Plugins/ and building writes Binaries/ and
#     Intermediate/ INTO the package directory. After that this script reports fail=4 and
#     Tools/fab_scan.sh reports ~253 violations — every one of them build output, not a
#     package defect. Measured 2026-08-04.
#   - Building from a DIRTY tree lets untracked files ride the broad `/Web/...` filter
#     rule into the package. That is how the old `present Web/package-lock.json` row ever
#     passed for a file that has never been tracked (see the `absent` row below).
# If you must re-verify after a build, re-package first.
set -u

# Only GitHub source distributions can ship an editor recipe in lieu of
# packages authored by the target editor. Fab always checks the seven graphs.
github_source=0
if [ "${1:-}" = "--github-source" ]; then
	github_source=1
	shift
fi
if [ $# -ne 1 ] || [ ! -d "$1" ]; then
	echo "usage: $0 [--github-source] <package-dir>" >&2
	exit 3
fi
PKG="$1"
pass=0; fail=0
ok()  { echo "PASS  $1"; pass=$((pass+1)); }
bad() { echo "FAIL  $1"; fail=$((fail+1)); }

present() { [ -e "$PKG/$1" ] && ok "present: $1" || bad "MISSING: $1"; }
absent()  { [ ! -e "$PKG/$1" ] && ok "absent:  $1" || bad "PRESENT (should not be): $1"; }

# FilterPlugin honored — Web rides, source-only
present "Web/package.json"
present "Web/README.md"
present "Web/smoke.mjs"
present "Web/packages/preact-vacuus/PREACT-LICENSE"
present "Web/packages/cli/bin/vacuus.mjs"
present "Web/apps/demo-hud"
absent  "Web/node_modules"
# ...and NOT the lockfile. It has never been tracked in any branch
# (`git log --all -- Web/package-lock.json` is empty) and Web/.gitignore:6 excludes it,
# so from a CLEAN CLONE it cannot exist. This row used to assert `present` and could
# only ever have passed against a dev tree where a stray local `npm install` left an
# untracked lockfile that the broad `/Web/...` filter rule then swept into the package —
# i.e. green on a dirty tree and red on a correct one, the wrong way round for a gate
# guarding a Fab submission (bead jn1). Asserting `absent` is what makes the row
# reproducible AND catches the dirty-tree leak it was previously hiding.
absent  "Web/package-lock.json"

# Backends struck from the vendored tree; the compiled subtree intact
absent  "Source/ThirdParty/RmlUi/Backends"
present "Source/ThirdParty/RmlUi/Source/SVG"
present "Source/ThirdParty/RmlUi/Source/Lottie"
present "Source/ThirdParty/lunasvg/LICENSE"
present "Source/ThirdParty/lunasvg/plutovg/LICENSE"
present "Source/ThirdParty/rlottie/COPYING"
present "Source/ThirdParty/rlottie/licenses/COPYING.FTL"
present "Source/ThirdParty/RmlUi/Source/Core"
present "Source/ThirdParty/RmlUi/Include/RmlUi/Core"

# THE RE-VENDOR SCRIPTS DO NOT SHIP -- the first thing Fab's technical review failed the
# 1.0 package on ("the plugin will not be compiled until executables are removed",
# 2026-08-16, bead VaCuus-1hy). M6 had decided to ship them as source with the exec bit
# stripped and fab_scan.sh whitelisted their shebangs, so BOTH gates blessed the exact
# shape a reviewer refused; these rows are that reversal's observable, and the whitelist
# entries are gone so the scan now reports either file if a filter change lets it back in.
absent  "Source/VaCuusJs/gen_relays.sh"
absent  "Source/VaCuusRml/gen_relays.sh"

# ...and the FILTER ITSELF ships, the third failure of that review: the rules that declare
# docs/ and Web/ deliberate never reached the reviewer, because BuildPlugin's default
# filter has no /Config/... rule (BuildPluginCommand.Automation.cs:459-472). The copy in
# the package is inert -- BuildPlugin reads the source tree's -- and exists to be read.
present "Config/FilterPlugin.ini"

# Licenses — every disclosure entry's in-tree pointer ships
present "Source/ThirdParty/RmlUi/LICENSE.txt"
present "Source/ThirdParty/RmlUi/Include/RmlUi/Core/Containers/LICENSE.txt"
present "Source/ThirdParty/RmlUi/Source/Debugger/LICENSE.txt"
present "Source/ThirdParty/quickjs-ng/LICENSE"
present "Content/DevUI/fonts/OFL.txt"
present "Content/DevUI/fonts/LatoLatin-Regular.ttf"

# Content rides whole (incl. the marker-only bundle asset)
present "Content/Bundles/DevUIBundle.uasset"
present "Content/DevUI/RefHud"
present "Content/DevUI/M5Hud/hud_bundle.js"
present "Content/DevUI/Northbound/northbound.rml"
present "Content/DevUI/Northbound/northbound.rcss"
present "Content/DevUI/Northbound/northbound.js"
present "Content/DevUI/Northbound/OFL.txt"
present "Content/DevUI/vacuus-game.rcss"
present "Web/apps/northbound/src/app.tsx"
present "Web/packages/preact-vacuus/src/game.tsx"
present "docs/buyer/game-components.md"
present "docs/buyer/preview.md"
present "docs/buyer/agent-tools.md"
present "docs/buyer/advanced-game-ui.md"
present "docs/buyer/rendering-2.md"
present "docs/buyer/scene-integration.md"
present "Content/DevUI/Features/scene.rml"
present "Content/DevUI/Features/scene.js"
present "Content/DevUI/Features/vault.rml"
present "Content/DevUI/Features/vault.js"
for asset in orb.svg crest.svg shard.svg elixir.svg vault-strip.rml vault-strip.rcss vault-strip.js; do
    present "Content/DevUI/Features/$asset"
done
present "Shaders/Private/VaCuusVault.ush"
present "Shaders/Private/VaCuusVaultSurface.ush"
present "Shaders/Private/VaCuusFjord.ush"
present "Content/DevUI/Features/vault.mesh.json"
present "Content/DevUI/Features/prism.rml"
present "Content/DevUI/materials.json"
for asset in lab.rml lab.rcss lab.js dial.svg check.json; do
	present "Content/DevUI/MaterialLab/$asset"
done
if [ "$github_source" = 1 ]; then
	absent "Content/Materials"
	recipe="docs/buyer/author_material_lab.py"
	if cmp -s "$(dirname "$0")/author_material_lab.py" "$PKG/$recipe"; then
		ok "Material Lab generator matches the release source"
	else
		bad "missing or stale Material Lab generator"
	fi
else
	for effect in Plasma Holo Frost Shield Loot Liquid Prism; do
		present "Content/Materials/M_Lab_$effect.uasset"
	done
fi
for guide in native-materials material-lab material-controls; do
	present "docs/buyer/$guide.md"
done
for asset in ops.rml ops.rcss ops.js topo.svg; do
	present "Content/DevUI/SummitOps/$asset"
done
for item in backpack binoculars boot camera carabiner first-aid goggles headlamp helmet jacket lantern mittens rations rope tent thermos ticket watch; do
	present "Content/DevUI/SummitOps/gear/$item.svg"
done
for asset in camp.rml camp.rcss camp.js camp.provenance.json afterglow.svg check.svg chevron.svg crate.svg icebreaker.svg lid.svg platform.svg shard.svg snow.svg sunburst.svg weather.svg wheel.svg; do
	present "Content/DevUI/Basecamp/$asset"
done
for suit in 0 1 2; do
	for part in .mesh.json .png -left.png -right.png; do
		present "Content/DevUI/Basecamp/character/scout-$suit$part"
	done
done
for asset in src/briefing.tsx src/camp.tsx src/field.ts cache.json gear.json quiet.json tour.json trail.json wheel.json; do
	present "Web/apps/basecamp/$asset"
done
present "Content/DevUI/vacuus-systems.rcss"
for asset in branching-dialogue.tsx comparison.tsx inventory.tsx radial.tsx packing.ts feedback.ts reload.js; do
	present "Web/packages/preact-vacuus/src/$asset"
done
present "Web/packages/preact-vacuus/src/motion-controls.tsx"
for asset in package.json src/relay.tsx check.json tour.json; do
	present "Web/apps/relay/$asset"
done
for asset in relay.rml relay.rcss relay.js relay.provenance.json world.rml world.rcss dock.rml chassis.rml lens.rml payload.rml chassis.svg lens.svg check.svg reticle.svg; do
	present "Content/DevUI/Relay/$asset"
done
present "Content/Movies/expedition-sky.webm"
for asset in expedition.rml expedition.rcss expedition.js expedition.provenance.json cloud.svg shelf.svg skyline.svg sun.svg widgets.rcss; do
	present "Content/DevUI/Expedition/$asset"
done
for asset in src/expedition.tsx src/camp.tsx src/bridge.ts src/ascent.tsx src/model.ts assets.json career.json controls.json crew.json gestures.json settings.json profiles.json tour.json; do
	present "Web/apps/expedition/$asset"
done
for component in expedition-kit journey; do
	present "Web/packages/preact-vacuus/src/$component.tsx"
done
present "Source/VaCuusEditor/Private/VaCuusWidgetExport.cpp"
for api in VaCuusGameSettings VaCuusMediaSurface VaCuusPartyPreviewComponent; do
	present "Source/VaCuusRender/Public/$api.h"
done
for lib in assets doctor import-ui verify-stage project-assets project-build project schema tokens; do
	present "Web/packages/cli/lib/$lib.mjs"
done
for guide in project-tools capture agent-qa expedition expedition-integration import-ui visual-audit basecamp gameplay-systems feedback-loading assets-and-tokens runtime-iteration model-integrations multiplayer-input; do
	present "docs/buyer/$guide.md"
done
present "Web/apps/summit-ops/src/ops.tsx"
present "Web/apps/summit-ops/src/cargo.ts"
for scenario in drag focus operations virtual; do
	present "Web/apps/summit-ops/$scenario.json"
done
for component in virtual focus viewport slots skills map effects; do
	present "Web/packages/preact-vacuus/src/$component.tsx"
done
present "docs/buyer/preview-windows.md"
present "docs/buyer/preview-macos.md"
present "docs/buyer/common-ui.md"
present "Content/DevUI/Features/stage.js"
present "Content/DevUI/RadioLog/radio.rml"
present "Content/DevUI/RadioLog/radio.rcss"
present "Content/DevUI/RadioLog/radio.js"
present "Content/DevUI/RadioLog/radio.provenance.json"
present "Content/DevUI/RadioLog/receiver.svg"
present "Content/DevUI/TrailConsole/trail.rml"
present "Content/DevUI/TrailConsole/trail.js"
present "Content/DevUI/TrailConsole/trail.rcss"
present "Content/DevUI/TrailConsole/beacon.svg"
present "Content/DevUI/TrailConsole/trail.provenance.json"
present "Content/DevUI/TrailConsole/bindings.rml"
present "Web/apps/radio-log/src/radio.tsx"
present "Web/packages/preact-vacuus/UNICODE-LICENSE"
present "Web/packages/preact-vacuus/src/graphemes.ts"
present "Web/packages/preact-vacuus/src/break-properties.ts"
present "Web/packages/preact-vacuus/src/typewriter.tsx"
present "Web/packages/preact-vacuus/src/input-prompt.tsx"

# CommonUI installs as a sibling plugin and has its own release archive.
absent  "Integrations/VaCuusCommonUI"

# Repo-only trees can never ship
absent  "Tools"
absent  ".git"
absent  ".beads"
absent  "CLAUDE.md"
# AGENTS.md USED TO BE AN `absent` ROW HERE, and it was right until 2026-08-09: the only
# AGENTS.md that existed was the repository's, about developing the plugin. The package now
# carries a DIFFERENT file of that name for the buyer's coding agent (bead VaCuus-avu), so
# the question changed from "is it here" to "which one is it" -- asserted below, by content.

# THE BUYER DOCUMENTATION SHIPS, and this is the positive form of what an `absent "docs"`
# row used to assert here. FilterPlugin.ini gained `/README.md` and `/docs/buyer/...` at
# c1394d6 (2026-08-03, "the package stops being a plugin nobody can be told how to use")
# precisely because the buyer-install simulation had graded GREEN only by reading these
# pages out of the DEV TREE. This script was last touched a day earlier (28fd5b9,
# 2026-08-02), so its `absent "docs"` row went stale on the spot and failed every correct
# package from then on (bead jn1). Every one of these four pages is cross-referenced BY
# NAME from the others — "gotchas.md #18" is a dead pointer without the file — so a
# missing page is a real delivery defect, not a tidiness one.
present "README.md"
present "docs/buyer/setup.md"
present "docs/buyer/gotchas.md"
present "docs/buyer/perf-guide.md"
present "docs/buyer/rcss-matrix.md"
present "docs/buyer/vector-assets.md"
present "docs/buyer/ui-recipes.md"
present "docs/buyer/game-components.md"
present "docs/buyer/game-input.md"
present "docs/buyer/markers.md"
present "docs/buyer/preview.md"
present "Content/DevUI/vector_demo.rml"
present "Content/DevUI/vectors/check.svg"
present "Content/DevUI/vectors/pulse.json"
present "Source/ThirdParty/lunasvg/plutovg/FTL.TXT"
present "Source/ThirdParty/rlottie/licenses/COPYING.MIT"
present "Source/ThirdParty/rlottie/licenses/COPYING.MPL"
present "Source/ThirdParty/rlottie/licenses/COPYING.SKIA"
present "Source/ThirdParty/rlottie/licenses/COPYING.PIX"
present "Source/ThirdParty/rlottie/licenses/COPYING.STB"
present "Source/ThirdParty/rlottie/licenses/COPYING.RPD"

# ...but the handoff is INTERNAL: it enumerates the owner's unrun hardware matrix, machine
# hostnames and bead ids. FilterPlugin.ini:70-76 excludes it with a later-wins rule; this
# row is that decision's observable.
absent  "docs/buyer/owner-handoff.md"
# Nothing outside docs/buyer/ ships — the research notes, specs, passport and plans are
# repo-only. (Checked as a directory: `-e` on docs/research is enough.)
absent  "docs/research"
absent  "docs/passport"
absent  "docs/superpowers"
absent  "docs/dev"

# Ships on purpose: it keeps a buyer's `npm install` output (the esbuild ELF) out of
# THEIR version control — the exact hazard class the fab_scan polices.
present "Web/.gitignore"

# Default-filter conventions: root Tests/ excluded (none exists), module test SOURCE ships
present "Source/VaCuus/Private/Tests"
absent  "Tests"

# The dry-run finding: the Fab source-only shape — no binaries, no UHT intermediates
absent  "Binaries"
absent  "Intermediate"
present "VaCuus.uplugin"
present "Resources"
present "Shaders"

# EVERY MODULE DECLARES ITS PLATFORMS -- the second Fab failure (bead VaCuus-1hy: "all
# listed modules need their own PlatformAllowList or PlatformDenyList key with values").
# Asserted on the PACKAGED descriptor and not the repository's, because BuildPlugin
# rewrites it (BuildPluginCommand.Automation.cs:433-445) and the key survives only if
# ModuleDescriptor.Write emits it (ModuleDescriptor.cs:432-440) -- which is the half a
# repo-side check could not see. One LoadingPhase per module is the module count.
MODULES="$(grep -c '"LoadingPhase"' "$PKG/VaCuus.uplugin" 2>/dev/null || echo 0)"
ALLOWED="$(grep -c '"PlatformAllowList"' "$PKG/VaCuus.uplugin" 2>/dev/null || echo 0)"
if [ "$MODULES" -gt 0 ] && [ "$ALLOWED" = "$MODULES" ]; then
	ok "every module in the packaged descriptor has PlatformAllowList ($ALLOWED/$MODULES)"
else
	bad "PlatformAllowList on $ALLOWED of $MODULES modules in the packaged descriptor"
fi

# ---------------------------------------------------------------- the buyer's front door
# Bead VaCuus-avu. Tools/fab_package.sh writes AGENTS.md into the package root from
# docs/buyer/agents-root.md; a package produced by RunUAT ALONE will not have it, and that
# is the point of asserting it here rather than trusting the step ran.
present "AGENTS.md"
present "docs/buyer/ai-guide.md"
present "THIRD-PARTY-NOTICES.md"
if cmp -s "$(dirname "$0")/../LICENSE.md" "$PKG/LICENSE.md"; then
	ok "MIT license matches the release source"
else
	bad "missing or outdated LICENSE.md"
fi
present "PACKAGE-MANIFEST.txt"

# ...and it must be the BUYER's file, not the repository's. The two are different documents
# with the same name: ours is about developing the plugin (beads, the two-tree build), and
# handing that to a buyer's coding agent would point it at a workflow that does not exist on
# its machine. A grep for a phrase only the buyer copy contains is what tells them apart --
# a `present` row cannot, because both would satisfy it.
if grep -q "instructions for AI coding agents" "$PKG/AGENTS.md" 2>/dev/null &&
   ! grep -q "beads" "$PKG/AGENTS.md" 2>/dev/null; then
	ok "AGENTS.md is the buyer copy, not the repository's dev one"
else
	bad "AGENTS.md is NOT the buyer copy (dev instructions would reach the buyer)"
fi

# The source of that file must NOT also ship: two front doors, one of them buried, and the
# same text in the package twice.
absent  "docs/buyer/agents-root.md"

echo "----"
echo "pass=$pass fail=$fail"
[ "$fail" = 0 ]
